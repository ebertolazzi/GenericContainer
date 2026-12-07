/*--------------------------------------------------------------------------*\
 |  Regression tests: I/O bridges (TOML, YAML, nlohmann JSON) and the C     |
 |  interface. Each case failed before the corresponding fix.               |
\*--------------------------------------------------------------------------*/

#include "gc_test_utils.hh"

#include <nlohmann/json.hpp>

#include "GenericContainer/GenericContainerInterface_C.h"
#include "GenericContainer/GenericContainerInterface_nlohmann.hh"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <cstdint>
#include <limits>
#include <sstream>
#include <string>

using namespace GC_namespace;
using gc_test::gc_equal;

namespace
{
  struct CGuard
  {
    std::string id;
    explicit CGuard( char const * name ) : id( name ) { REQUIRE( GC_new( id.c_str() ) == 0 ); }
    ~CGuard() { GC_delete( id.c_str() ); }
  };

  GenericContainer toml_roundtrip( GenericContainer const & g )
  {
    GenericContainer r;
    REQUIRE( r.from_toml( g.to_toml() ) );
    return r;
  }

  GenericContainer yaml_roundtrip( GenericContainer const & g )
  {
    GenericContainer r;
    std::string const y = g.to_yaml();
    INFO( y );
    REQUIRE( r.from_yaml( y ) );
    return r;
  }
}  // namespace

// ---------------------------------------------------------------------------
// 1. to_toml with empty children
// ---------------------------------------------------------------------------

TEST_CASE( "to_toml skips NOTYPE values and survives an empty root", "[regression][toml]" )
{
  GenericContainer g;
  g["a"];  // NOTYPE child
  g["b"] = 1;
  std::string text;
  REQUIRE_NOTHROW( text = g.to_toml() );
  GenericContainer r;
  REQUIRE( r.from_toml( text ) );
  CHECK( r.get_type() == GC_type::MAP );
  CHECK_FALSE( r.exists( "a" ) );
  CHECK( std::as_const( r )( "b" ).get_int() == 1 );

  GenericContainer v;
  v.set_vector( 3 );
  v[1] = 7;  // elements 0 and 2 stay NOTYPE
  REQUIRE_NOTHROW( text = v.to_toml() );

  GenericContainer empty;
  std::ostringstream os;
  CHECK( empty.to_toml( os ) );
  CHECK( os.str().empty() );
}

// ---------------------------------------------------------------------------
// 2. from_toml 64-bit integers
// ---------------------------------------------------------------------------

TEST_CASE( "from_toml keeps 64-bit integers", "[regression][toml]" )
{
  GenericContainer g;
  REQUIRE( g.from_toml( std::string( "a = [3000000000]\nb = 3000000000\nc = 5\nd = [1, 2, 3]\ne = [1, -3000000000]\n"
                                     "f = -2147483648\ng = 2147483648\n" ) ) );
  GenericContainer const & c = g;
  CHECK( c( "a" ).get_type() == GC_type::VEC_LONG );
  CHECK( c( "a" ).get_vec_long()[0] == 3000000000LL );
  CHECK( c( "b" ).get_type() == GC_type::LONG );
  CHECK( c( "b" ).get_long() == 3000000000LL );
  CHECK( c( "c" ).get_type() == GC_type::INTEGER );
  CHECK( c( "d" ).get_type() == GC_type::VEC_INTEGER );
  CHECK( c( "e" ).get_type() == GC_type::VEC_LONG );
  CHECK( c( "e" ).get_vec_long()[1] == -3000000000LL );
  CHECK( c( "f" ).get_type() == GC_type::INTEGER );
  CHECK( c( "g" ).get_type() == GC_type::LONG );
}

TEST_CASE( "TOML round trip of VEC_LONG", "[regression][toml]" )
{
  GenericContainer h;
  h["v"].set_vec_long( 2 );
  h["v"].get_long_at( 0 ) = 3000000000LL;
  h["v"].get_long_at( 1 ) = 1;
  GenericContainer r = toml_roundtrip( h );
  CHECK( std::as_const( r )( "v" ).get_type() == GC_type::VEC_LONG );
  CHECK( gc_equal( h, r ) );
}

// ---------------------------------------------------------------------------
// 6. TOML matrices
// ---------------------------------------------------------------------------

TEST_CASE( "TOML matrices round trip with tags, shape and data order", "[regression][toml]" )
{
  GenericContainer g;
  {
    auto & M = g["mi"].set_mat_int( 2, 3 );
    for ( std::size_t i = 0; i < M.size(); ++i ) M[i] = static_cast<int_type>( 10 * i - 7 );
    auto & L = g["ml"].set_mat_long( 3, 2 );
    for ( std::size_t i = 0; i < L.size(); ++i ) L[i] = 3000000000LL + static_cast<long_type>( i );
    auto & R = g["mr"].set_mat_real( 2, 2 );
    R( 0, 0 ) = 1.5;
    R( 1, 0 ) = -2.25;
    R( 0, 1 ) = 1.0 / 3.0;
    R( 1, 1 ) = 1e-300;
    auto & C = g["mc"].set_mat_complex( 2, 3 );
    for ( std::size_t j = 0; j < 3; ++j )
      for ( std::size_t i = 0; i < 2; ++i ) C( i, j ) = complex_type( double( i ) + 0.5, double( j ) - 1.0 / 7.0 );
  }

  std::string const text = g.to_toml();
  CHECK( text.find( "$mat_integer" ) != std::string::npos );
  CHECK( text.find( "$mat_long" ) != std::string::npos );
  CHECK( text.find( "$mat_real" ) != std::string::npos );
  CHECK( text.find( "$mat_complex" ) != std::string::npos );

  GenericContainer r;
  REQUIRE( r.from_toml( text ) );
  GenericContainer const & c = r;
  REQUIRE( c( "mi" ).get_type() == GC_type::MAT_INTEGER );
  REQUIRE( c( "ml" ).get_type() == GC_type::MAT_LONG );
  REQUIRE( c( "mr" ).get_type() == GC_type::MAT_REAL );
  REQUIRE( c( "mc" ).get_type() == GC_type::MAT_COMPLEX );
  CHECK( c( "mi" ).num_rows() == 2 );
  CHECK( c( "mi" ).num_cols() == 3 );
  CHECK( c( "ml" ).num_rows() == 3 );
  CHECK( c( "ml" ).num_cols() == 2 );
  CHECK( c( "mc" ).num_rows() == 2 );
  CHECK( c( "mc" ).num_cols() == 3 );
  CHECK( gc_equal( g, r ) );
}

TEST_CASE( "TOML malformed matrix table stays a plain map", "[regression][toml]" )
{
  GenericContainer r;
  REQUIRE( r.from_toml( std::string( "[m.\"$mat_real\"]\n\"$nrows\" = 2\n\"$ncols\" = 2\n\"$data\" = [1.0]\n" ) ) );
  CHECK( std::as_const( r )( "m" ).get_type() == GC_type::MAP );
}

// ---------------------------------------------------------------------------
// 3. nlohmann JSON integer ranges
// ---------------------------------------------------------------------------

TEST_CASE( "JSON integers above INT32_MAX do not wrap", "[regression][json]" )
{
  GenericContainer g;
  REQUIRE( g.from_json( std::string( R"({"a":3000000000,"b":2147483648,"c":4294967295,"d":-2147483649,)"
                                     R"("e":2147483647,"f":-2147483648,"g":9223372036854775807,)"
                                     R"("h":-9223372036854775808,"i":4294967296})" ) ) );
  GenericContainer const & c = g;
  CHECK( c( "a" ).get_type() == GC_type::LONG );
  CHECK( c( "a" ).get_long() == 3000000000LL );
  CHECK( c( "b" ).get_type() == GC_type::LONG );
  CHECK( c( "b" ).get_long() == 2147483648LL );
  CHECK( c( "c" ).get_long() == 4294967295LL );
  CHECK( c( "d" ).get_long() == -2147483649LL );
  CHECK( c( "e" ).get_type() == GC_type::INTEGER );
  CHECK( c( "e" ).get_int() == 2147483647 );
  CHECK( c( "f" ).get_type() == GC_type::INTEGER );
  CHECK( c( "f" ).get_int() == -2147483647 - 1 );
  CHECK( c( "g" ).get_long() == std::numeric_limits<std::int64_t>::max() );
  CHECK( c( "h" ).get_long() == std::numeric_limits<std::int64_t>::min() );
  CHECK( c( "i" ).get_long() == 4294967296LL );
}

TEST_CASE( "JSON integers above INT64_MAX are rejected, not corrupted", "[regression][json]" )
{
  GenericContainer g;
  CHECK_FALSE( g.from_json( std::string( R"({"a":18446744073709551615})" ) ) );
  CHECK_THROWS( nlohmann::json::parse( R"(9223372036854775808)" ).get<GenericContainer>() );
}

// ---------------------------------------------------------------------------
// 4. C getters are read-only
// ---------------------------------------------------------------------------

TEST_CASE( "C getters never modify the container", "[regression][c_api]" )
{
  CGuard g( "reg_c_get" );
  REQUIRE( GC_set_vector( 2 ) == 0 );
  REQUIRE( GC_push_vector_position( 0 ) == 0 );
  REQUIRE( GC_set_bool( 1 ) == 0 );
  REQUIRE( GC_pop_head() == 0 );
  REQUIRE( GC_push_vector_position( 1 ) == 0 );
  REQUIRE( GC_set_int( 1 ) == 0 );
  REQUIRE( GC_pop_head() == 0 );

  auto * gc = static_cast<GenericContainer *>( GC_mem_ptr( "reg_c_get" ) );
  REQUIRE( gc != nullptr );
  GenericContainer const before = *gc;

  CHECK( GC_get_bool_at_pos( 0 ) == 1 );
  CHECK( GC_get_int_at_pos( 1 ) == 1 );
  CHECK( GC_get_bool_at_pos( 0 ) == 1 );  // still true after the first read

  CHECK( std::as_const( *gc )[0].get_type() == GC_type::BOOL );
  CHECK( std::as_const( *gc )[1].get_type() == GC_type::INTEGER );
  CHECK( gc_equal( *gc, before ) );
}

TEST_CASE( "C getters do not grow the container", "[regression][c_api]" )
{
  CGuard g( "reg_c_grow" );
  int const vals[2]{ 4, 5 };
  REQUIRE( GC_set_vector_of_int( vals, 2 ) == 0 );
  CHECK( GC_get_vector_size() == 2 );
  try
  {
    (void) GC_get_int_at_pos( 5 );
  }
  catch ( ... )
  {
  }
  CHECK( GC_get_vector_size() == 2 );

  auto * gc = static_cast<GenericContainer *>( GC_mem_ptr( "reg_c_grow" ) );
  REQUIRE( gc != nullptr );
  gc->set_mat_real( 2, 2 );
  CHECK( GC_get_real_at_coor( 1, 1 ) == 0.0 );
  CHECK( gc->get_type() == GC_type::MAT_REAL );
}

// ---------------------------------------------------------------------------
// 5. YAML writer
// ---------------------------------------------------------------------------

TEST_CASE( "to_yaml writes reals with round-trip precision", "[regression][yaml]" )
{
  double const vals[]{ 0.1234567891,
                       1.0 / 3.0,
                       -1e-300,
                       1e300,
                       std::numeric_limits<double>::max(),
                       std::numeric_limits<double>::min(),
                       123456789.123456789,
                       1e20,
                       -0.0 };
  for ( double const v : vals )
  {
    GenericContainer g;
    g["x"] = v;
    GenericContainer r = yaml_roundtrip( g );
    REQUIRE( std::as_const( r )( "x" ).get_type() == GC_type::REAL );
    CHECK( std::as_const( r )( "x" ).get_real() == v );
    CHECK( std::signbit( std::as_const( r )( "x" ).get_real() ) == std::signbit( v ) );
  }
}

TEST_CASE( "to_yaml keeps integral reals real", "[regression][yaml]" )
{
  GenericContainer g;
  g["v"].set_vec_real( 2 );
  g["v"].get_real_at( 0 ) = 1.0;
  g["v"].get_real_at( 1 ) = 2.0;
  g["s"] = 1.0;
  GenericContainer r = yaml_roundtrip( g );
  CHECK( std::as_const( r )( "v" ).get_type() == GC_type::VEC_REAL );
  CHECK( std::as_const( r )( "s" ).get_type() == GC_type::REAL );
  CHECK( gc_equal( g, r ) );
}

TEST_CASE( "to_yaml writes NaN and Inf as .nan/.inf", "[regression][yaml]" )
{
  double const inf = std::numeric_limits<double>::infinity();
  GenericContainer g;
  g["n"] = std::numeric_limits<double>::quiet_NaN();
  g["p"] = inf;
  g["m"] = -inf;
  g["v"].set_vec_real( 3 );
  g["v"].get_real_at( 0 ) = std::numeric_limits<double>::quiet_NaN();
  g["v"].get_real_at( 1 ) = inf;
  g["v"].get_real_at( 2 ) = -inf;
  std::string const y = g.to_yaml();
  CHECK( y.find( ".nan" ) != std::string::npos );
  CHECK( y.find( "-.inf" ) != std::string::npos );

  GenericContainer r = yaml_roundtrip( g );
  GenericContainer const & c = r;
  REQUIRE( c( "n" ).get_type() == GC_type::REAL );
  CHECK( std::isnan( c( "n" ).get_real() ) );
  CHECK( c( "p" ).get_real() == inf );
  CHECK( c( "m" ).get_real() == -inf );
  REQUIRE( c( "v" ).get_type() == GC_type::VEC_REAL );
  CHECK( std::isnan( c( "v" ).get_vec_real()[0] ) );
  CHECK( c( "v" ).get_vec_real()[1] == inf );
  CHECK( c( "v" ).get_vec_real()[2] == -inf );
}

TEST_CASE( "YAML complex numbers round trip", "[regression][yaml]" )
{
  GenericContainer g;
  g["c"] = complex_type( 1.0, 2.0 );
  g["d"] = complex_type( 0.1234567891, -1.0 / 3.0 );
  g["vc"].set_vec_complex( 2 );
  g["vc"].get_complex_at( 0 ) = complex_type( 1.0, -2.0 );
  g["vc"].get_complex_at( 1 ) = complex_type( 0.0, 3.5 );
  g["s"] = "1+2i";  // a real string must stay a string
  GenericContainer r = yaml_roundtrip( g );
  GenericContainer const & c = r;
  REQUIRE( c( "c" ).get_type() == GC_type::COMPLEX );
  CHECK( c( "c" ).get_complex() == complex_type( 1.0, 2.0 ) );
  CHECK( c( "d" ).get_complex() == complex_type( 0.1234567891, -1.0 / 3.0 ) );
  REQUIRE( c( "vc" ).get_type() == GC_type::VEC_COMPLEX );
  CHECK( c( "vc" ).get_vec_complex()[0] == complex_type( 1.0, -2.0 ) );
  CHECK( c( "vc" ).get_vec_complex()[1] == complex_type( 0.0, 3.5 ) );
  CHECK( c( "s" ).get_type() == GC_type::STRING );
  CHECK( gc_equal( g, r ) );
}

TEST_CASE( "to_yaml leaves the caller's stream flags alone", "[regression][yaml]" )
{
  GenericContainer p;
  p["a"] = reinterpret_cast<void *>( 0x1234 );
  p["b"] = -1;

  std::ostringstream           os;
  std::ios_base::fmtflags const flags = os.flags();
  auto const                    prec  = os.precision();
  p.to_yaml( os );
  CHECK( os.flags() == flags );
  CHECK( os.precision() == prec );
  os << 255;
  CHECK( os.str().size() > 3 );
  CHECK( os.str().substr( os.str().size() - 3 ) == "255" );

  GenericContainer r;
  REQUIRE( r.from_yaml( p.to_yaml() ) );
  CHECK( std::as_const( r )( "b" ).get_int() == -1 );

  // stream the caller already put in hex mode: values are still written in decimal
  GenericContainer q;
  q["b"] = -1;
  q["l"] = 3000000000LL;
  std::ostringstream hex_os;
  hex_os << std::hex;
  q.to_yaml( hex_os );
  GenericContainer r2;
  REQUIRE( r2.from_yaml( hex_os.str() ) );
  CHECK( std::as_const( r2 )( "b" ).get_int() == -1 );
  CHECK( std::as_const( r2 )( "l" ).get_long() == 3000000000LL );
}

TEST_CASE( "to_yaml quotes map keys when needed", "[regression][yaml]" )
{
  GenericContainer g;
  g["a: b"]    = 1;
  g["#x"]      = 2;
  g[""]        = 3;
  g["true"]    = 4;
  g["null"]    = 5;
  g["123"]     = 6;
  g["- x"]     = 7;
  g["plain"]   = 8;
  g["a b"]     = 9;
  g["with\"q"] = 10;
  g["{x}"]     = 11;
  g["~"]       = 12;
  g["key.v-2"] = 13;

  GenericContainer r = yaml_roundtrip( g );
  REQUIRE( r.get_type() == GC_type::MAP );
  CHECK( r.get_map().size() == g.get_map().size() );
  for ( auto const & [k, v] : g.get_map() )
  {
    INFO( "key [" << k << "]" );
    REQUIRE( r.exists( k ) );
    CHECK( std::as_const( r )( k ).get_int() == v.get_int() );
  }
}

// ---------------------------------------------------------------------------
// C API: no C++ exception may escape an extern "C" function
// ---------------------------------------------------------------------------

TEST_CASE( "C getters return neutral values on type mismatch", "[regression][c_api]" )
{
  CGuard g( "reg_c_mismatch" );
  REQUIRE( GC_set_vector( 2 ) == 0 );
  REQUIRE( GC_push_vector_position( 0 ) == 0 );
  REQUIRE( GC_set_real( 1.5 ) == 0 );
  REQUIRE( GC_pop_head() == 0 );
  REQUIRE( GC_push_vector_position( 1 ) == 0 );
  REQUIRE( GC_set_string( "text" ) == 0 );
  REQUIRE( GC_pop_head() == 0 );

  CHECK( GC_get_int_at_pos( 0 ) == 0 );         // REAL element read as int
  CHECK( GC_get_bool_at_pos( 1 ) == 0 );        // STRING element read as bool
  CHECK( std::string( GC_get_string_at_pos( 0 ) ).empty() );
  CHECK( std::isnan( GC_get_real_at_pos( 1 ) ) );
  CHECK( std::isnan( GC_get_complex_real_at_pos( 1 ) ) );
  CHECK( std::isnan( GC_get_complex_imag_at_pos( 1 ) ) );
  c_complex_type const z = GC_get_complex_at_pos( 1 );
  CHECK( std::isnan( z.real ) );
  CHECK( std::isnan( z.imag ) );

  // out of range and negative positions
  CHECK( GC_get_int_at_pos( 99 ) == 0 );
  CHECK( GC_get_int_at_pos( -1 ) == 0 );
  CHECK( GC_get_bool_at_pos( -1 ) == 0 );
  CHECK( std::string( GC_get_string_at_pos( -1 ) ).empty() );
  CHECK( std::isnan( GC_get_real_at_pos( -1 ) ) );

  // matrix accessors on a non-matrix, and negative coordinates on a matrix
  CHECK( std::isnan( GC_get_real_at_coor( 0, 0 ) ) );
  CHECK( std::isnan( GC_get_complex_real_at_coor( 0, 0 ) ) );
  CHECK( std::isnan( GC_get_complex_imag_at_coor( 0, 0 ) ) );
  CHECK( std::isnan( GC_get_complex_at_coor( 0, 0 ).real ) );
  auto * gc = static_cast<GenericContainer *>( GC_mem_ptr( "reg_c_mismatch" ) );
  REQUIRE( gc != nullptr );
  gc->set_mat_real( 2, 2 );
  CHECK( std::isnan( GC_get_real_at_coor( -1, 0 ) ) );
  CHECK( GC_get_real_at_coor( 1, 1 ) == 0.0 );
  CHECK( GC_get_matrix_num_rows() == 2 );

  // scalar getters on a container of another type
  REQUIRE( GC_set_string( "abc" ) == 0 );
  CHECK( GC_get_int() == 0 );
  CHECK( GC_get_bool() == 0 );
  CHECK( GC_get_long() == 0 );
  CHECK( std::isnan( GC_get_real() ) );
  CHECK( std::isnan( GC_get_complex_re() ) );
  CHECK( std::isnan( GC_get_complex_im() ) );
  CHECK( std::isnan( GC_get_complex().real ) );
  CHECK( std::string( GC_get_string() ) == "abc" );
  REQUIRE( GC_set_int( 3 ) == 0 );
  CHECK( std::string( GC_get_string() ).empty() );
}

TEST_CASE( "C API rejects negative sizes, negative positions and NULL arguments", "[regression][c_api]" )
{
  CGuard g( "reg_c_negative" );
  int const    iv[2]{ 1, 2 };
  double const rv[2]{ 1.0, 2.0 };
  char const * sv[2]{ "a", "b" };

  CHECK( GC_set_vector( -1 ) != 0 );
  CHECK( GC_set_vector_of_bool( iv, -1 ) != 0 );
  CHECK( GC_set_vector_of_int( iv, -5 ) != 0 );
  CHECK( GC_set_vector_of_real( rv, -1 ) != 0 );
  CHECK( GC_set_vector_of_complex( rv, rv, -1 ) != 0 );
  CHECK( GC_set_vector_of_string( sv, -1 ) != 0 );
  CHECK( GC_set_vector_of_int( nullptr, 2 ) != 0 );
  CHECK( GC_set_vector_of_real( nullptr, 2 ) != 0 );
  CHECK( GC_set_vector_of_string( nullptr, 2 ) != 0 );
  CHECK( GC_get_type() == 0 );  // nothing was stored by the failed calls

  REQUIRE( GC_set_vector( 2 ) == 0 );
  CHECK( GC_push_vector_position( -1 ) != 0 );
  CHECK( GC_get_vector_size() == 2 );  // and the vector did not grow
  CHECK( GC_push_map_position( nullptr ) != 0 );
  CHECK( GC_set_complex( nullptr ) != 0 );
  CHECK( GC_push_complex( nullptr ) != 0 );

  // zero-length vectors are legal
  CHECK( GC_set_vector_of_int( nullptr, 0 ) == 0 );
  CHECK( GC_get_vector_size() == 0 );

  // NULL ids
  CHECK( GC_new( nullptr ) != 0 );
  CHECK( GC_select( nullptr ) != 0 );
  CHECK( GC_delete( nullptr ) != 0 );
  CHECK( GC_mem_ptr( nullptr ) == nullptr );
  CHECK( GC_get_vector_size() == 0 );  // active container unchanged
}

TEST_CASE( "GC_get_next_key before GC_init_map_key does not crash", "[regression][c_api]" )
{
  CGuard g( "reg_c_nextkey" );
  REQUIRE( GC_set_map() == 0 );
  REQUIRE( GC_push_map_position( "k" ) == 0 );
  REQUIRE( GC_set_int( 1 ) == 0 );
  REQUIRE( GC_pop_head() == 0 );
  char const * key = GC_get_next_key();  // no init: must not dereference a null map
  REQUIRE( key != nullptr );
  CHECK( std::string( key ).empty() );
  REQUIRE( GC_init_map_key() == 0 );
  key = GC_get_next_key();
  REQUIRE( key != nullptr );
  CHECK( std::string( key ) == "k" );
}
