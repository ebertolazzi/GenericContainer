/*--------------------------------------------------------------------------*\
 |  Regression tests: serialization hardening and the formatted-data        |
 |  table readers/writers (Serialize/Support/Tables). Each case failed      |
 |  before the corresponding fix.                                           |
\*--------------------------------------------------------------------------*/

#include "gc_test_utils.hh"

#include <catch2/catch_test_macros.hpp>

#include <bit>
#include <clocale>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <sstream>
#include <string>
#include <vector>

using namespace GC_namespace;
using gc_test::gc_equal;

namespace
{
  using bytes = std::vector<uint8_t>;

  void put_i32( bytes & b, int32_t const v )
  {
    for ( int k = 0; k < 4; ++k ) b.push_back( uint8_t( ( uint32_t( v ) >> ( 8 * k ) ) & 0xFF ) );
  }

  void put_tag( bytes & b, GC_type const t ) { put_i32( b, int32_t( t ) ); }

  int32_t de_ser( GenericContainer & gc, bytes const & b ) { return gc.de_serialize( int32_t( b.size() ), b.data() ); }

  std::string message_of( auto && f )
  {
    try
    {
      f();
    }
    catch ( std::exception const & e )
    {
      return e.what();
    }
    return {};
  }

  bool contains( std::string const & s, char const * what ) { return s.find( what ) != std::string::npos; }

  // `n` nested one-element VECTORs around a NOTYPE leaf: depth n + 1.
  bytes nested_vectors( int const n )
  {
    bytes b;
    for ( int k = 0; k < n; ++k )
    {
      put_tag( b, GC_type::VECTOR );
      put_i32( b, 1 );
    }
    put_tag( b, GC_type::NOTYPE );
    return b;
  }

  uint64_t bits( double const x ) { return std::bit_cast<uint64_t>( x ); }
}  // namespace

// ---------------------------------------------------------------------------
// 1. de_serialize never pre-sizes from an untrusted count
// ---------------------------------------------------------------------------
TEST_CASE( "de_serialize rejects element counts the remaining bytes cannot encode", "[regression][io2][serialize]" )
{
  for ( auto const t : { GC_type::VECTOR, GC_type::VEC_STRING, GC_type::MAP } )
  {
    // 16 payload bytes: VECTOR holds at most 4, VEC_STRING 3, MAP 1 element
    bytes b;
    put_tag( b, t );
    put_i32( b, 1000 );
    b.resize( b.size() + 16, 0 );
    GenericContainer dst;
    INFO( "type " << int( t ) );
    CHECK_THROWS_AS( de_ser( dst, b ), std::runtime_error );
  }

  // a small buffer claiming many elements at every level must fail fast
  // (and, being a few hundred bytes, cannot make the parser allocate megabytes)
  bytes b;
  for ( int k = 0; k < 100; ++k )
  {
    put_tag( b, GC_type::VECTOR );
    put_i32( b, int32_t( ( 4 * 100 + 64 ) / 4 ) );
  }
  b.resize( b.size() + 64, 0 );
  GenericContainer dst;
  CHECK_THROWS_AS( de_ser( dst, b ), std::runtime_error );
}

// ---------------------------------------------------------------------------
// 2. nesting depth limit
// ---------------------------------------------------------------------------
TEST_CASE( "de_serialize caps the nesting depth at 512", "[regression][io2][serialize]" )
{
  {
    bytes const      ok{ nested_vectors( 511 ) };  // depth 512
    GenericContainer dst;
    CHECK( de_ser( dst, ok ) == int32_t( ok.size() ) );
    // round trip of the accepted maximum
    bytes const again{ dst.serialize() };
    CHECK( again == ok );
  }
  {
    bytes const      bad{ nested_vectors( 512 ) };  // depth 513
    GenericContainer dst;
    std::string const msg{ message_of( [&] { de_ser( dst, bad ); } ) };
    CHECK( contains( msg, "512" ) );
  }
  {
    // would overflow the C stack without the cap (200k levels, 1.6 MB)
    bytes const      bad{ nested_vectors( 200000 ) };
    GenericContainer dst;
    CHECK_THROWS_AS( de_ser( dst, bad ), std::runtime_error );
  }
  {
    // same through maps: key "k" (len 2) + value
    bytes b;
    for ( int k = 0; k < 1000; ++k )
    {
      put_tag( b, GC_type::MAP );
      put_i32( b, 1 );
      put_i32( b, 2 );
      b.push_back( 'k' );
      b.push_back( 0 );
    }
    put_tag( b, GC_type::NOTYPE );
    GenericContainer dst;
    CHECK_THROWS_AS( de_ser( dst, b ), std::runtime_error );
  }
}

// ---------------------------------------------------------------------------
// 3. overflow safe size checks
// ---------------------------------------------------------------------------
TEST_CASE( "de_serialize size checks do not overflow 64 bits", "[regression][io2][serialize]" )
{
  // 2^30 * 2^30 * 16 == 2^64 wraps to 0: the old check accepted it and then
  // attempted an exabyte allocation.
  for ( auto const t : { GC_type::MAT_INTEGER, GC_type::MAT_LONG, GC_type::MAT_REAL, GC_type::MAT_COMPLEX } )
  {
    bytes b;
    put_tag( b, t );
    put_i32( b, 1 << 30 );
    put_i32( b, 1 << 30 );
    b.resize( b.size() + 64, 0 );
    GenericContainer dst;
    INFO( "type " << int( t ) );
    CHECK_THROWS_AS( de_ser( dst, b ), std::runtime_error );

    bytes c;
    put_tag( c, t );
    put_i32( c, std::numeric_limits<int32_t>::max() );
    put_i32( c, std::numeric_limits<int32_t>::max() );
    c.resize( c.size() + 64, 0 );
    CHECK_THROWS_AS( de_ser( dst, c ), std::runtime_error );

    bytes d;  // negative dimension
    put_tag( d, t );
    put_i32( d, -1 );
    put_i32( d, -1 );
    d.resize( d.size() + 64, 0 );
    CHECK_THROWS_AS( de_ser( dst, d ), std::runtime_error );
  }

  // empty matrices with a huge zero dimension are legal and cheap
  bytes z;
  put_tag( z, GC_type::MAT_REAL );
  put_i32( z, std::numeric_limits<int32_t>::max() );
  put_i32( z, 0 );
  GenericContainer dz;
  CHECK( de_ser( dz, z ) == int32_t( z.size() ) );
  CHECK( dz.get_mat_real().num_rows() == std::size_t( std::numeric_limits<int32_t>::max() ) );
  CHECK( dz.get_mat_real().size() == 0 );

  // vectors: count * element size cannot overflow either
  for ( auto const t : { GC_type::VEC_COMPLEX, GC_type::VEC_REAL, GC_type::VEC_LONG, GC_type::VEC_INTEGER,
                         GC_type::VEC_BOOL, GC_type::VEC_POINTER } )
  {
    bytes b;
    put_tag( b, t );
    put_i32( b, std::numeric_limits<int32_t>::max() );
    b.resize( b.size() + 64, 0 );
    GenericContainer dst;
    CHECK_THROWS_AS( de_ser( dst, b ), std::runtime_error );
  }
}

// ---------------------------------------------------------------------------
// 4. matrices are written with exactly nr*nc elements
// ---------------------------------------------------------------------------
TEST_CASE( "serialize rejects a matrix whose storage differs from nr*nc", "[regression][io2][serialize]" )
{
  GenericContainer gc;
  auto &           m = gc.set_mat_real( 2, 2 );
  for ( std::size_t k = 0; k < m.size(); ++k ) m[k] = double( k );

  // consistent matrix still round trips
  GenericContainer back;
  back.de_serialize( gc.serialize() );
  CHECK( gc_equal( back, gc ) );

  m.push_back( 99.0 );  // storage now has 5 elements for a 2 x 2 matrix
  CHECK_THROWS_AS( gc.mem_size(), std::runtime_error );
  bytes buf( 256 );
  CHECK_THROWS_AS( gc.serialize( int32_t( buf.size() ), buf.data() ), std::runtime_error );
  CHECK_THROWS_AS( gc.serialize(), std::runtime_error );
}

// ---------------------------------------------------------------------------
// 6. strong guarantee and message
// ---------------------------------------------------------------------------
TEST_CASE( "failed de_serialize leaves the target untouched", "[regression][io2][serialize]" )
{
  GenericContainer src;
  src["a"] = 1;
  src["v"] = vec_real_type{ 1, 2, 3 };
  src["s"] = "text";
  bytes const full{ src.serialize() };

  GenericContainer dst;
  dst["keep"] = "me";
  dst["list"] = vec_int_type{ 4, 5, 6 };
  GenericContainer const reference{ dst };

  for ( std::size_t len = 0; len < full.size(); ++len )
  {
    INFO( "prefix " << len );
    CHECK_THROWS_AS( dst.de_serialize( int32_t( len ), full.data() ), std::runtime_error );
    REQUIRE( gc_equal( dst, reference ) );
  }
  CHECK( dst.de_serialize( int32_t( full.size() ), full.data() ) == int32_t( full.size() ) );
  CHECK( gc_equal( dst, src ) );

  std::string const msg{ message_of( [&] { dst.de_serialize( 2, full.data() ); } ) };
  CHECK( contains( msg, "de_serialize" ) );
}

// ---------------------------------------------------------------------------
// 7. pointers
// ---------------------------------------------------------------------------
TEST_CASE( "POINTER and VEC_POINTER keep their value through serialization", "[regression][io2][serialize]" )
{
  int          x{ 0 }, y{ 0 };
  GenericContainer gc;
  gc["p"] = static_cast<void *>( &x );
  gc["vp"].set_vec_pointer( vec_pointer_type{ &x, nullptr, &y } );
  GenericContainer back;
  back.de_serialize( gc.serialize() );
  CHECK( std::as_const( back )( "p" ).get_pointer<int *>() == &x );
  auto const & vp = std::as_const( back )( "vp" ).get_vec_pointer();
  REQUIRE( vp.size() == 3 );
  CHECK( vp[0] == &x );
  CHECK( vp[1] == nullptr );
  CHECK( vp[2] == &y );
}

// ---------------------------------------------------------------------------
// 8. CRLF
// ---------------------------------------------------------------------------
TEST_CASE( "table readers accept CRLF files", "[regression][io2][tables]" )
{
  std::string const text{ "a b\r\n1 2\r\n3 4\r\n" };
  {
    std::istringstream in( text );
    GenericContainer   gc;
    gc.read_formatted_data( in );
    CHECK( std::as_const( gc )( "headers" ).get_vec_string() == vec_string_type{ "a", "b" } );
    auto const & d = std::as_const( gc )( "data" ).get_vector();
    REQUIRE( d.size() == 2 );
    CHECK( d[0].get_vec_real() == vec_real_type{ 1, 3 } );
    CHECK( d[1].get_vec_real() == vec_real_type{ 2, 4 } );
  }
  {
    std::istringstream in( text );
    GenericContainer   gc;
    gc.read_formatted_data2( in );
    CHECK( std::as_const( gc )( "headers" ).get_vec_string() == vec_string_type{ "a", "b" } );
    CHECK( std::as_const( gc )( "data" )( "b" ).get_vec_real() == vec_real_type{ 2, 4 } );
  }
}

// ---------------------------------------------------------------------------
// 9. duplicate headers
// ---------------------------------------------------------------------------
TEST_CASE( "read_formatted_data2 rejects duplicate header names", "[regression][io2][tables]" )
{
  std::istringstream in( "x y x\n1 2 3\n" );
  GenericContainer   gc;
  std::string const  msg{ message_of( [&] { gc.read_formatted_data2( in ); } ) };
  CHECK( contains( msg, "duplicate" ) );
  CHECK( contains( msg, "`x'" ) );

  // the vector flavour keeps the columns separate and is unaffected
  std::istringstream in2( "x y x\n1 2 3\n" );
  GenericContainer   g2;
  g2.read_formatted_data( in2 );
  CHECK( std::as_const( g2 )( "data" ).get_vector()[2].get_vec_real() == vec_real_type{ 3 } );
}

// ---------------------------------------------------------------------------
// 10. comments and blank lines
// ---------------------------------------------------------------------------
TEST_CASE( "comment characters only start a comment at word boundaries", "[regression][io2][tables]" )
{
  std::string const text{
    "# leading comment\n"
    "eff% rate   # header comment\n"
    "\n"
    "   % indented comment line\n"
    "1 2 # trailing comment\n"
    "   \t\n"
    "3 4%\n"  // '%' glued to the token: not a comment -> invalid number
  };
  {
    // the glued '%' is reported with its line; on failure the container is
    // left untouched (strong guarantee)
    std::istringstream in( text );
    GenericContainer   gc;
    gc[ "keep" ] = 1;
    std::string const  msg{ message_of( [&] { gc.read_formatted_data( in ); } ) };
    CHECK( contains( msg, "4%" ) );
    CHECK( contains( msg, "line 7" ) );
    CHECK( std::as_const( gc ).exists( "keep" ) );
    CHECK( !std::as_const( gc ).exists( "headers" ) );
  }
  std::string const good{
    "# leading comment\n"
    "eff% rate   # header comment\n"
    "\n"
    "   % indented comment line\n"
    "1 2 # trailing comment\n"
    "   \t\n"
    "3 4 % tail\n"
    "\n"
    "5 6\n"
  };
  {
    std::istringstream in( good );
    GenericContainer   gc;
    gc.read_formatted_data( in );
    CHECK( std::as_const( gc )( "headers" ).get_vec_string() == vec_string_type{ "eff%", "rate" } );
    auto const & d = std::as_const( gc )( "data" ).get_vector();
    // blank lines are skipped (the old reader stopped at the first one)
    CHECK( d[0].get_vec_real() == vec_real_type{ 1, 3, 5 } );
    CHECK( d[1].get_vec_real() == vec_real_type{ 2, 4, 6 } );
  }
  {
    std::istringstream in( good );
    GenericContainer   gc;
    gc.read_formatted_data2( in );
    CHECK( std::as_const( gc )( "data" )( "eff%" ).get_vec_real() == vec_real_type{ 1, 3, 5 } );
    CHECK( std::as_const( gc )( "data" )( "rate" ).get_vec_real() == vec_real_type{ 2, 4, 6 } );
  }
}

TEST_CASE( "read_formatted_data2 still parses `#!` parameters", "[regression][io2][tables]" )
{
  std::istringstream in( "#! alpha = 2.5\n#! name = abc\n#! beta = 1.5xyz\nt v\n0 1\n" );
  GenericContainer   gc, pars;
  gc.read_formatted_data2( in, "#%", " \t", &pars );
  CHECK( pars( "alpha" ).get_type() == GC_type::REAL );
  CHECK( pars( "alpha" ).get_real() == 2.5 );
  CHECK( pars( "name" ).get_string() == "abc" );
  CHECK( pars( "beta" ).get_string() == "1.5xyz" );  // not a number: kept verbatim
  CHECK( std::as_const( gc )( "data" )( "t" ).get_vec_real() == vec_real_type{ 0 } );
}

// ---------------------------------------------------------------------------
// 11. number parsing
// ---------------------------------------------------------------------------
TEST_CASE( "table readers validate numbers and report the line", "[regression][io2][tables]" )
{
  {
    std::istringstream in( "a b\n1 2\n3 abc\n" );
    GenericContainer   gc;
    std::string const  msg{ message_of( [&] { gc.read_formatted_data( in ); } ) };
    CHECK( contains( msg, "abc" ) );
    CHECK( contains( msg, "line 3" ) );
  }
  {
    std::istringstream in( "a b\n1 2\n1.5x 3\n" );
    GenericContainer   gc;
    std::string const  msg{ message_of( [&] { gc.read_formatted_data2( in ); } ) };
    CHECK( contains( msg, "1.5x" ) );
    CHECK( contains( msg, "line 3" ) );
  }
  {
    std::istringstream in( "a b c d\n+2 1e3 nan -inf\n" );
    GenericContainer   gc;
    gc.read_formatted_data( in );
    auto const & d = std::as_const( gc )( "data" ).get_vector();
    CHECK( d[0].get_vec_real()[0] == 2.0 );
    CHECK( d[1].get_vec_real()[0] == 1000.0 );
    CHECK( std::isnan( d[2].get_vec_real()[0] ) );
    CHECK( d[3].get_vec_real()[0] == -std::numeric_limits<double>::infinity() );
  }
}

TEST_CASE( "table readers do not depend on the C locale", "[regression][io2][tables]" )
{
  std::string const old{ std::setlocale( LC_NUMERIC, nullptr ) };
  bool              switched{ false };
  for ( char const * name : { "de_DE.UTF-8", "de_DE", "it_IT.UTF-8", "fr_FR.UTF-8" } )
    if ( std::setlocale( LC_NUMERIC, name ) != nullptr )
    {
      switched = true;
      break;
    }
  std::istringstream in( "a\n1.5\n" );
  GenericContainer   gc;
  gc.read_formatted_data( in );
  std::setlocale( LC_NUMERIC, old.c_str() );
  CHECK( std::as_const( gc )( "data" )( 0 ).get_vec_real() == vec_real_type{ 1.5 } );
  if ( !switched ) WARN( "no decimal-comma locale installed: locale independence not exercised" );
}

// ---------------------------------------------------------------------------
// 12. write_table round trips doubles and keeps the stream state
// ---------------------------------------------------------------------------
TEST_CASE( "write_table writes round-trip precision without touching the stream", "[regression][io2][tables]" )
{
  vec_real_type const values{ 0.1 + 0.2,
                              1.0 / 3.0,
                              std::numeric_limits<double>::denorm_min(),
                              std::numeric_limits<double>::max(),
                              -1e-300,
                              123456789.123456789,
                              0.0,
                              -0.0,
                              1.0 };
  vec_string_type const headers{ "v", "w" };
  vector_type           data( 2 );
  data[0] = values;
  data[1] = values;

  std::ostringstream os;
  os.precision( 3 );
  auto const flags_before{ os.flags() };
  write_table( headers, data, os );
  CHECK( os.precision() == 3 );
  CHECK( os.flags() == flags_before );

  std::istringstream in( os.str() );
  GenericContainer   back;
  back.read_formatted_data( in );
  auto const & col = std::as_const( back )( "data" ).get_vector()[0].get_vec_real();
  REQUIRE( col.size() == values.size() );
  for ( std::size_t k = 0; k < values.size(); ++k )
  {
    INFO( "row " << k );
    CHECK( bits( col[k] ) == bits( values[k] ) );
  }

  // matrix flavour
  mat_real_type m( values.size(), 1 );
  for ( std::size_t k = 0; k < values.size(); ++k ) m( k, 0 ) = values[k];
  std::ostringstream os2;
  write_table( vec_string_type{ "v" }, m, os2 );
  std::istringstream in2( os2.str() );
  GenericContainer   back2;
  back2.read_formatted_data( in2 );
  auto const & col2 = std::as_const( back2 )( "data" ).get_vector()[0].get_vec_real();
  REQUIRE( col2.size() == values.size() );
  for ( std::size_t k = 0; k < values.size(); ++k ) CHECK( bits( col2[k] ) == bits( values[k] ) );

  // non finite values survive too
  vector_type nf( 1 );
  nf[0] = vec_real_type{ std::numeric_limits<double>::infinity(), -std::numeric_limits<double>::infinity(),
                         std::numeric_limits<double>::quiet_NaN() };
  std::ostringstream os3;
  write_table( vec_string_type{ "n" }, nf, os3 );
  std::istringstream in3( os3.str() );
  GenericContainer   back3;
  back3.read_formatted_data( in3 );
  auto const & c3 = std::as_const( back3 )( "data" ).get_vector()[0].get_vec_real();
  REQUIRE( c3.size() == 3 );
  CHECK( c3[0] == std::numeric_limits<double>::infinity() );
  CHECK( c3[1] == -std::numeric_limits<double>::infinity() );
  CHECK( std::isnan( c3[2] ) );
}

// ---------------------------------------------------------------------------
// 13. scalar columns
// ---------------------------------------------------------------------------
TEST_CASE( "write_table rejects non-vector columns before writing anything", "[regression][io2][tables]" )
{
  vec_string_type const headers{ "a", "b" };
  vector_type           data( 2 );
  data[0] = vec_real_type{ 1.0 };
  data[1] = 3.0;  // scalar REAL: 1 element, used to pass validation and fail mid-output
  std::ostringstream os;
  std::string const  msg{ message_of( [&] { write_table( headers, data, os ); } ) };
  CHECK( contains( msg, "column 1" ) );
  CHECK( contains( msg, "scalar" ) );
  CHECK( os.str().empty() );
  CHECK_THROWS_AS( write_table_formatted( headers, data, os ), std::runtime_error );
  CHECK( os.str().empty() );

  // a VECTOR column with a non numeric element is also caught up front
  data[1].set_vector( 1 );
  data[1][0] = "text";
  CHECK_THROWS_AS( write_table( headers, data, os ), std::runtime_error );
  CHECK( os.str().empty() );

  // numeric VECTOR columns are fine
  data[1].set_vector( 1 );
  data[1][0] = 7;
  write_table( headers, data, os, ',' );
  CHECK( os.str() == "a,b\n1,7\n" );
}

// ---------------------------------------------------------------------------
// 14. from_file extension matching
// ---------------------------------------------------------------------------
TEST_CASE( "from_file matches extensions case-insensitively", "[regression][io2][support]" )
{
  namespace fs = std::filesystem;
  fs::path const dir{ fs::temp_directory_path() / "gc_io2_from_file_case" };
  fs::create_directories( dir );
  struct Case
  {
    char const * name;
    char const * body;
  };
  Case const cases[]{
    { "upper.JSON", "{\"a\": 1}" },
    { "mixed.Yml", "a: 1\n" },
    { "upper.YAML", "a: 1\n" },
    { "upper.TOML", "a = 1\n" },
  };
  for ( auto const & c : cases )
  {
    fs::path const p{ dir / c.name };
    {
      std::ofstream f( p );
      f << c.body;
    }
    GenericContainer gc;
    INFO( c.name );
    CHECK( gc.from_file( p.string() ) );
    CHECK( gc.exists( "a" ) );
    fs::remove( p );
  }
  fs::remove( dir );
}
