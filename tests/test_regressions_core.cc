/*--------------------------------------------------------------------------*\
 |  Regression tests for core bugs found with ASan/UBSan: aliasing in       |
 |  assignment and typed setters, out-of-bounds reads, element overwrite    |
 |  in get_*_at, spurious first element on push, size-0 allocation, int     |
 |  truncation in get_if_exists, collapse of mixed numeric vectors, stream  |
 |  flags left by dump, yaml/toml dispatch in from_file, and unsigned       |
 |  assignment wrap-around. Run under ASan/UBSan to catch the memory ones.  |
\*--------------------------------------------------------------------------*/

#include "gc_test_utils.hh"

#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <utility>

using namespace GC_namespace;

// 1 ------------------------------------------------------------------------
TEST_CASE( "move assignment from a child of itself", "[regression][aliasing]" )
{
  {
    GenericContainer gc;
    gc["a"]["b"] = 1;
    gc           = std::move( gc["a"] );
    REQUIRE( gc.get_type() == GC_type::MAP );
    CHECK( std::as_const( gc )( "b" ).get_int() == 1 );
    CHECK( gc.get_num_elements() == 1 );
  }
  {
    GenericContainer gc;
    gc["a"] = 1;
    gc["z"] = 2;
    gc      = std::move( gc["a"] );
    REQUIRE( gc.get_type() == GC_type::INTEGER );
    CHECK( gc.get_int() == 1 );
  }
}

TEST_CASE( "copy assignment and self swap with aliasing", "[regression][aliasing]" )
{
  GenericContainer gc;
  gc["a"]["b"] = 7;
  gc           = std::as_const( gc )( "a" );
  REQUIRE( gc.get_type() == GC_type::MAP );
  CHECK( std::as_const( gc )( "b" ).get_int() == 7 );

  GenericContainer x;
  x = 3;
  x.swap( x );
  CHECK( x.get_int() == 3 );
}

// 2 ------------------------------------------------------------------------
TEST_CASE( "typed setters whose source lives inside *this", "[regression][aliasing]" )
{
  {
    GenericContainer gc;
    gc["v"].set_vec_real( 3 );
    gc["v"].get_vec_real()[1] = 2.5;
    gc                        = gc["v"].get_vec_real();
    REQUIRE( gc.get_type() == GC_type::VEC_REAL );
    CHECK( std::as_const( gc ).get_vec_real() == vec_real_type{ 0, 2.5, 0 } );
  }
  {
    GenericContainer gc;
    gc.set_mat_real( 2, 2 );
    gc.get_real_at( 0, 0 ) = 7;
    gc.set_mat_real( gc.get_mat_real() );
    CHECK( std::as_const( gc ).get_mat_real()( 0, 0 ) == 7 );
  }
  {
    GenericContainer gc;
    gc["s"] = "hello";
    gc.set_string( gc["s"].get_string() );
    CHECK( gc.get_type() == GC_type::STRING );
    CHECK( gc.get_string() == "hello" );
  }
  {
    GenericContainer gc;
    gc.set_string( "abcdef" );
    gc.set_string( string_view( gc.get_string() ).substr( 2, 3 ) );
    CHECK( gc.get_string() == "cde" );
  }
  {
    GenericContainer gc;
    gc["v"].set_vec_string( vec_string_type{ "x", "y" } );
    gc.set_vec_string( gc["v"].get_vec_string() );
    CHECK( std::as_const( gc ).get_vec_string() == vec_string_type{ "x", "y" } );
  }
  {
    GenericContainer gc;
    gc["v"].set_vec_int( vec_int_type{ 4, 5 } );
    gc.from_gc( gc["v"] );
    REQUIRE( gc.get_type() == GC_type::VEC_INTEGER );
    CHECK( std::as_const( gc ).get_vec_int() == vec_int_type{ 4, 5 } );
  }
  {
    GenericContainer gc;
    gc["v"].set_vector( 2 );
    gc["v"][0] = 1;
    gc["v"][1] = 2;
    gc.from_gc( gc["v"] );  // generic VECTOR source, destination (a MAP) of another type
    REQUIRE( gc.get_type() == GC_type::VECTOR );
    CHECK( gc.get_num_elements() == 2 );
    CHECK( std::as_const( gc )( 1 ).get_int() == 2 );
  }
  {
    GenericContainer gc;
    gc.set_vec_real( vec_real_type{ 1, 2 } );
    gc.from_gc( gc );  // self load is a no-op
    CHECK( std::as_const( gc ).get_vec_real() == vec_real_type{ 1, 2 } );
  }
}

// 3 ------------------------------------------------------------------------
TEST_CASE( "get_number_at is bounds checked", "[regression][bounds]" )
{
  GenericContainer gc;
  gc = vec_real_type{ 1, 2 };
  CHECK( std::as_const( gc ).get_number_at( 1 ) == 2 );
  CHECK_THROWS_AS( std::as_const( gc ).get_number_at( 2 ), std::runtime_error );
  CHECK_THROWS_AS( std::as_const( gc ).get_complex_number_at( 2 ), std::runtime_error );

  GenericContainer m;
  m.set_mat_int( 2, 2 );
  CHECK_NOTHROW( std::as_const( m ).get_number_at( 3 ) );
  CHECK_THROWS_AS( std::as_const( m ).get_number_at( 4 ), std::runtime_error );
  CHECK_THROWS_AS( std::as_const( m ).get_complex_number_at( 4 ), std::runtime_error );

  GenericContainer v;
  v.set_vector( 1 );
  v[0] = 1.0;
  CHECK_THROWS_AS( std::as_const( v ).get_number_at( 1 ), std::runtime_error );
}

TEST_CASE( "write_table validates its input", "[regression][bounds][tables]" )
{
  vec_string_type headers{ "a", "b" };
  vector_type     data( 2 );
  data[0] = vec_real_type{ 1, 2, 3 };
  data[1] = vec_real_type{ 1 };
  std::ostringstream os;
  CHECK_THROWS_AS( write_table( headers, data, os ), std::runtime_error );
  CHECK_THROWS_AS( write_table_formatted( headers, data, os ), std::runtime_error );

  vec_string_type one_header{ "a" };
  CHECK_THROWS_AS( write_table( one_header, data, os ), std::runtime_error );  // header count mismatch

  mat_real_type mat( 2, 2 );
  CHECK_THROWS_AS( write_table( one_header, mat, os ), std::runtime_error );
  CHECK_THROWS_AS( write_table_formatted( one_header, mat, os ), std::runtime_error );

  // empty input: nothing to write, no out-of-bounds access
  std::ostringstream empty_out;
  CHECK_NOTHROW( write_table( vec_string_type{}, vector_type{}, empty_out ) );
  CHECK_NOTHROW( write_table_formatted( vec_string_type{}, vector_type{}, empty_out ) );
  CHECK( empty_out.str().empty() );

  // well formed table still works
  data[1] = vec_real_type{ 4, 5, 6 };
  std::ostringstream good;
  write_table( headers, data, good, ',' );
  CHECK( good.str() == "a,b\n1,4\n2,5\n3,6\n" );
}

// 4 ------------------------------------------------------------------------
TEST_CASE( "non-const get_*_at keeps existing elements of a generic vector", "[regression][get_at]" )
{
  GenericContainer gc;
  gc.set_vector( 5 );
  gc[0] = 3.14;
  gc[1] = true;
  gc[2] = long_type( 1LL << 40 );
  gc[3] = complex_type( 1, 2 );
  gc[4] = "str";
  CHECK( gc.get_real_at( 0 ) == 3.14 );
  CHECK( gc.get_bool_at( 1 ) == true );
  CHECK( gc.get_long_at( 2 ) == ( 1LL << 40 ) );
  CHECK( gc.get_complex_at( 3 ) == complex_type( 1, 2 ) );
  CHECK( gc.get_string_at( 4 ) == "str" );
  // and the stored values are untouched
  CHECK( std::as_const( gc )( 0 ).get_real() == 3.14 );
  CHECK( std::as_const( gc )( 1 ).get_bool() == true );
  CHECK( std::as_const( gc )( 2 ).get_long() == ( 1LL << 40 ) );
  CHECK( std::as_const( gc )( 3 ).get_complex() == complex_type( 1, 2 ) );
  CHECK( std::as_const( gc )( 4 ).get_string() == "str" );

  // empty elements are still initialised; an element of another type still throws
  GenericContainer e;
  e.set_vector( 2 );
  e[0].set_int( 1 );
  CHECK( e.get_real_at( 1 ) == 0.0 );
  CHECK( e.get_type() == GC_type::VECTOR );
  CHECK_THROWS_AS( e.get_string_at( 0 ), std::runtime_error );
  CHECK_THROWS_AS( e.get_real_at( 0 ), std::runtime_error );
}

TEST_CASE( "get_real_at on a scalar real keeps its value", "[regression][get_at]" )
{
  GenericContainer gc;
  gc.set_real( 2.5 );
  CHECK( gc.get_real_at( 0 ) == 2.5 );
}

// 5 ------------------------------------------------------------------------
TEST_CASE( "push on an empty container gives exactly the pushed elements", "[regression][push]" )
{
  {
    GenericContainer g;
    g.push_real( 1 );
    g.push_real( 2 );
    CHECK( g.get_type() == GC_type::VEC_REAL );
    CHECK( std::as_const( g ).get_vec_real() == vec_real_type{ 1, 2 } );
  }
  {
    GenericContainer g;
    g.push_int( 1 );
    g.push_int( 2 );
    CHECK( std::as_const( g ).get_vec_int() == vec_int_type{ 1, 2 } );
  }
  {
    GenericContainer g;
    g.push_long( 1 );
    CHECK( std::as_const( g ).get_vec_long() == vec_long_type{ 1 } );
  }
  {
    GenericContainer g;
    g.push_complex( 1, 2 );
    CHECK( std::as_const( g ).get_vec_complex() == vec_complex_type{ complex_type( 1, 2 ) } );
  }
  {
    GenericContainer g;
    g.push_string( "a" );
    g.push_string( "b" );
    CHECK( g.get_num_elements() == 2 );
    CHECK( std::as_const( g ).get_vec_string() == vec_string_type{ "a", "b" } );
  }
  {
    // promote_to_vec_*() itself keeps its documented NOTYPE -> singleton behaviour
    GenericContainer g;
    g.promote_to_vec_int();
    CHECK( std::as_const( g ).get_vec_int() == vec_int_type{ 0 } );
  }
}

// 6 ------------------------------------------------------------------------
TEST_CASE( "size 0 really clears an existing vector", "[regression][size0]" )
{
  GenericContainer g;
  g = vec_real_type{ 1, 2, 3 };
  g = vec_real_type{};
  CHECK( g.get_type() == GC_type::VEC_REAL );
  CHECK( std::as_const( g ).get_vec_real().empty() );

  g.set_vec_int( 3 );
  g.set_vec_int( 0 );
  CHECK( std::as_const( g ).get_vec_int().empty() );

  g.set_vector( 2 );
  g.set_vector( 0 );
  CHECK( std::as_const( g ).get_vector().empty() );

  GenericContainer src;
  src.set_vec_real( 0 );
  GenericContainer dst;
  dst = vec_real_type{ 1, 2 };
  dst.from_gc( src );
  CHECK( std::as_const( dst ).get_vec_real().empty() );

  GenericContainer sv;
  sv.set_vector( 0 );
  GenericContainer dv;
  dv.set_vector( 3 );
  dv.from_gc( sv );
  CHECK( std::as_const( dv ).get_vector().empty() );
}

TEST_CASE( "read_formatted_data twice replaces the first table", "[regression][size0]" )
{
  GenericContainer g;
  std::istringstream first( "a b\n1 2\n3 4\n" );
  g.read_formatted_data( first );
  std::istringstream second( "c d\n5 6\n" );
  g.read_formatted_data( second );
  CHECK( std::as_const( g )( "headers" ).get_vec_string() == vec_string_type{ "c", "d" } );
  auto const & data = std::as_const( g )( "data" ).get_vector();
  REQUIRE( data.size() == 2 );
  CHECK( data[0].get_vec_real() == vec_real_type{ 5 } );
  CHECK( data[1].get_vec_real() == vec_real_type{ 6 } );
}

// 7 ------------------------------------------------------------------------
TEST_CASE( "get_if_exists(int_type) rejects out-of-range long", "[regression][get_if_exists]" )
{
  GenericContainer g;
  g["big"]   = long_type( 4294967301LL );
  g["small"] = long_type( 5 );
  int_type v{ -1 };
  CHECK_FALSE( g.get_if_exists( "big", v ) );
  CHECK( v == -1 );
  CHECK( g.get_if_exists( "small", v ) );
  CHECK( v == 5 );
}

// 8 ------------------------------------------------------------------------
TEST_CASE( "collapse of mixed numeric vectors", "[regression][collapse]" )
{
  {
    GenericContainer g;
    g.set_vector( 2 );
    g[0] = 1.0;
    g[1] = complex_type( 1, 2 );
    CHECK_NOTHROW( g.collapse() );
    REQUIRE( g.get_type() == GC_type::VEC_COMPLEX );
    CHECK( std::as_const( g ).get_vec_complex() == vec_complex_type{ complex_type( 1, 0 ), complex_type( 1, 2 ) } );
  }
  {
    GenericContainer g;
    g.set_vector( 2 );
    g[0] = 1;
    g[1] = complex_type( 0, 1 );
    g.collapse();
    CHECK( g.get_type() == GC_type::VEC_COMPLEX );
  }
  {
    // must not pick VEC_INTEGER and truncate 1.5
    GenericContainer g;
    g.set_vector( 2 );
    g[0] = 1.5;
    g[1] = vec_int_type{ 2 };
    g.collapse();
    REQUIRE( g.get_type() == GC_type::MAT_REAL );
    CHECK( std::as_const( g ).get_mat_real()( 0, 0 ) == 1.5 );
    CHECK( std::as_const( g ).get_mat_real()( 0, 1 ) == 2.0 );
  }
  {
    // a long next to an int vector needs long, not int
    GenericContainer g;
    g.set_vector( 2 );
    g[0] = long_type( 1LL << 40 );
    g[1] = vec_int_type{ 2 };
    g.collapse();
    REQUIRE( g.get_type() == GC_type::MAT_LONG );
    CHECK( std::as_const( g ).get_mat_long()( 0, 0 ) == ( 1LL << 40 ) );
  }
  {
    // cases that already worked are unchanged
    GenericContainer g;
    g.set_vector( 2 );
    g[0] = 1;
    g[1] = 2.5;
    g.collapse();
    CHECK( g.get_type() == GC_type::VEC_REAL );

    GenericContainer h;
    h.set_vector( 2 );
    h[0] = vec_int_type{ 1, 2 };
    h[1] = vec_int_type{ 3, 4 };
    h.collapse();
    CHECK( h.get_type() == GC_type::MAT_INTEGER );

    GenericContainer s;
    s.set_vector( 2 );
    s[0] = "a";
    s[1] = 1;
    CHECK_NOTHROW( s.collapse() );
    CHECK( s.get_type() == GC_type::VECTOR );
  }
}

// 9 ------------------------------------------------------------------------
TEST_CASE( "dump restores the stream flags after printing a pointer", "[regression][dump]" )
{
  GenericContainer g;
  g["p"] = reinterpret_cast<void *>( 0x10 );
  g["q"] = 10;
  std::ostringstream os;
  g.dump( os );
  os << 10;
  std::string const text{ os.str() };
  CHECK( text.find( "0x10" ) != std::string::npos );
  CHECK( text.find( "0xa" ) == std::string::npos );
  CHECK( text.find( "10\n10" ) != std::string::npos );  // q then the trailing 10 are decimal
  CHECK( ( os.flags() & std::ios_base::hex ) == 0 );

  GenericContainer v;
  v.set_vec_pointer( 2 );
  v.get_vec_pointer()[0] = reinterpret_cast<void *>( 0x10 );
  v.get_vec_pointer()[1] = reinterpret_cast<void *>( 0x20 );
  std::ostringstream ov;
  v.dump( ov );
  CHECK( ( ov.flags() & std::ios_base::hex ) == 0 );
  CHECK( ov.str().find( "vec_pointer(1):" ) != std::string::npos );  // index printed in decimal
}

// 10 -----------------------------------------------------------------------
TEST_CASE( "from_file parses yaml and toml", "[regression][from_file]" )
{
  auto const dir = std::filesystem::temp_directory_path();
  auto const y   = dir / "gc_regression_core.yaml";
  auto const yml = dir / "gc_regression_core.yml";
  auto const t   = dir / "gc_regression_core.toml";
  {
    std::ofstream( y ) << "a: 1\nb: [1, 2]\n";
    std::ofstream( yml ) << "a: 2\n";
    std::ofstream( t ) << "a = 3\n";
  }
  GenericContainer gy;
  CHECK( gy.from_file( y.string() ) );
  CHECK( std::as_const( gy )( "a" ).get_as_int() == 1 );
  GenericContainer gyml;
  CHECK( gyml.from_file( yml.string() ) );
  CHECK( std::as_const( gyml )( "a" ).get_as_int() == 2 );
  GenericContainer gt;
  CHECK( gt.from_file( t.string() ) );
  CHECK( std::as_const( gt )( "a" ).get_as_int() == 3 );
  std::error_code ec;
  std::filesystem::remove( y, ec );
  std::filesystem::remove( yml, ec );
  std::filesystem::remove( t, ec );
}

// minor --------------------------------------------------------------------
TEST_CASE( "unsigned assignment does not wrap", "[regression][unsigned]" )
{
  GenericContainer g;
  g = uint_type( 3000000000u );
  CHECK( g.get_type() == GC_type::LONG );
  CHECK( g.get_long() == 3000000000LL );

  g = uint_type( 7u );
  CHECK( g.get_type() == GC_type::INTEGER );
  CHECK( g.get_int() == 7 );

  g = ulong_type( 1ULL << 40 );
  CHECK( g.get_long() == ( 1LL << 40 ) );

  ulong_type const too_big{ static_cast<ulong_type>( INT64_MAX ) + 1u };
  CHECK_THROWS_AS( g = too_big, std::runtime_error );
}

TEST_CASE( "get_value<long_type> keeps 64 bits", "[regression][unsigned]" )
{
  GenericContainer g;
  g = long_type( 1LL << 40 );
  CHECK( g.get_as_long() == ( 1LL << 40 ) );
  g = 1.0e12;
  CHECK( g.get_as_long() == 1000000000000LL );
}
