/*--------------------------------------------------------------------------*\
 |  Regression tests, second batch of core bugs found with ASan/UBSan:      |
 |  same-type from_gc/load/merge whose source lives inside the destination, |
 |  resize to index SIZE_MAX, operator[](i) wiping scalars and typed vectors,|
 |  get_*_at leaving the container promoted after throwing, copyto_* with   |
 |  an output that aliases the container, set(unsigned) wrap-around, mat    |
 |  size overflow, data race in dump(), wrong error message.                |
 |  Run under ASan/UBSan (and TSan for the threaded test).                  |
\*--------------------------------------------------------------------------*/

#include "gc_test_utils.hh"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <cstdint>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

using namespace GC_namespace;
using Catch::Matchers::ContainsSubstring;

namespace
{
  constexpr std::size_t kMaxIdx = std::numeric_limits<std::size_t>::max();
}

// 1 ------------------------------------------------------------------------
TEST_CASE( "from_gc with a MAP source inside a MAP destination", "[regression2][aliasing]" )
{
  GenericContainer gc;
  gc["v"]["v"] = 1;
  gc["v"]["z"] = 2;
  gc.from_gc( gc["v"] );
  REQUIRE( gc.get_type() == GC_type::MAP );
  CHECK( gc.get_num_elements() == 2 );
  CHECK( std::as_const( gc )( "v" ).get_int() == 1 );
  CHECK( std::as_const( gc )( "z" ).get_int() == 2 );
}

TEST_CASE( "from_gc with a VECTOR source inside a VECTOR destination", "[regression2][aliasing]" )
{
  GenericContainer a;
  a.set_vector( 1 );
  a[0].set_vector( 3 );
  a[0][0] = 1;
  a[0][1] = 2;
  a[0][2] = 3;
  a.from_gc( a[0] );
  REQUIRE( a.get_type() == GC_type::VECTOR );
  REQUIRE( a.get_num_elements() == 3 );
  CHECK( std::as_const( a )( 0 ).get_int() == 1 );
  CHECK( std::as_const( a )( 2 ).get_int() == 3 );
}

TEST_CASE( "load and merge with a source inside the destination", "[regression2][aliasing]" )
{
  {
    GenericContainer gc;
    gc["v"]["v"] = 1;
    gc["v"]["z"] = 2;
    gc.load( gc["v"] );
    CHECK( std::as_const( gc )( "v" ).get_int() == 1 );
    CHECK( std::as_const( gc )( "z" ).get_int() == 2 );
  }
  {
    GenericContainer a;
    a["sub"]["sub"] = 1;
    a["sub"]["k"]   = 2;
    a.merge( a["sub"], "" );
    REQUIRE( a.get_type() == GC_type::MAP );
    CHECK( a.get_num_elements() == 2 );
    CHECK( std::as_const( a )( "sub" ).get_int() == 1 );
    CHECK( std::as_const( a )( "k" ).get_int() == 2 );
  }
  {
    // destination inside the source
    GenericContainer gc;
    gc["a"]["b"] = 1;
    gc["a"].from_gc( gc );
    // from_gc REPLACES the destination: gc["a"] becomes a copy of the old gc
    REQUIRE( gc["a"].get_type() == GC_type::MAP );
    CHECK( std::as_const( gc )( "a" ).get_num_elements() == 1 );
    CHECK( std::as_const( gc )( "a" )( "a" )( "b" ).get_int() == 1 );
  }
}

// 2 ------------------------------------------------------------------------
TEST_CASE( "an index that cannot be resized to is rejected", "[regression2][bounds]" )
{
  GenericContainer v;
  v.set_vec_int( vec_int_type{ 1, 2, 3 } );
  CHECK_THROWS_AS( v.get_int_at( kMaxIdx ), std::runtime_error );
  CHECK( v.get_type() == GC_type::VEC_INTEGER );
  CHECK( v.get_num_elements() == 3 );

  GenericContainer g;
  g.set_vector( 2 );
  CHECK_THROWS_AS( g[kMaxIdx], std::runtime_error );
  CHECK( g.get_num_elements() == 2 );

  GenericContainer e;  // NOTYPE must stay NOTYPE
  CHECK_THROWS_AS( e.get_real_at( kMaxIdx ), std::runtime_error );
  CHECK_THROWS_AS( e.get_bool_at( kMaxIdx ), std::runtime_error );
  CHECK_THROWS_AS( e.get_string_at( kMaxIdx ), std::runtime_error );
  CHECK_THROWS_AS( e.get_complex_at( kMaxIdx ), std::runtime_error );
  CHECK_THROWS_AS( e.get_long_at( kMaxIdx ), std::runtime_error );
  CHECK_THROWS_AS( e[kMaxIdx], std::runtime_error );
  CHECK( e.get_type() == GC_type::NOTYPE );

  GenericContainer r;
  r.set_vec_real( vec_real_type{ 1 } );
  CHECK_THROWS_AS( r.get_real_at( kMaxIdx ), std::runtime_error );
  CHECK_THROWS_AS( r.get_real_at( kMaxIdx - 1 ), std::exception );  // too large to allocate
  CHECK( std::as_const( r ).get_vec_real() == vec_real_type{ 1 } );
}

// 3 ------------------------------------------------------------------------
TEST_CASE( "operator[](size_t) never discards data of another type", "[regression2][promotion]" )
{
  {
    GenericContainer gc;
    gc.set_vec_real( vec_real_type{ 1, 2 } );
    gc[0];
    REQUIRE( gc.get_type() == GC_type::VECTOR );
    REQUIRE( gc.get_num_elements() == 2 );
    CHECK( std::as_const( gc )( 0 ).get_real() == 1 );
    CHECK( std::as_const( gc )( 1 ).get_real() == 2 );
  }
  {
    GenericContainer gc;
    gc = 5;
    gc[1] = 6;
    REQUIRE( gc.get_type() == GC_type::VECTOR );
    CHECK( gc.get_num_elements() == 2 );
    CHECK( std::as_const( gc )( 0 ).get_int() == 5 );
    CHECK( std::as_const( gc )( 1 ).get_int() == 6 );
  }
  {
    GenericContainer gc;  // NOTYPE: allocate as before
    gc[2] = 1;
    REQUIRE( gc.get_type() == GC_type::VECTOR );
    CHECK( gc.get_num_elements() == 3 );
  }
  {
    GenericContainer gc;  // map: historical auto-conversion to an empty vector
    gc["k"] = 1;
    gc[0]   = 2;
    REQUIRE( gc.get_type() == GC_type::VECTOR );
    CHECK( gc.get_num_elements() == 1 );
  }
}

TEST_CASE( "operator[](key) keeps the historical auto-conversion to map", "[regression2][autoconvert]" )
{
  // deliberately unchanged: a non-map container is replaced by an empty map
  // (see test_operators.cc "[autoconvert]")
  GenericContainer s;
  s    = "text";
  s["k"] = 1;
  REQUIRE( s.get_type() == GC_type::MAP );
  CHECK( s.get_num_elements() == 1 );
}

// 4 ------------------------------------------------------------------------
TEST_CASE( "a throwing get_*_at leaves the container unchanged", "[regression2][promotion]" )
{
  {
    GenericContainer a;
    a.set_vec_long( vec_long_type{ 1, 2, 3 } );
    CHECK_THROWS_AS( a.get_int_at( 0 ), std::runtime_error );
    REQUIRE( a.get_type() == GC_type::VEC_LONG );
    CHECK( std::as_const( a ).get_vec_long() == vec_long_type{ 1, 2, 3 } );
  }
  {
    GenericContainer a;
    a.set_vec_real( vec_real_type{ 1, 2 } );
    CHECK_THROWS_AS( a.get_long_at( 1 ), std::runtime_error );
    CHECK_THROWS_AS( a.get_bool_at( 0 ), std::runtime_error );
    CHECK_THROWS_AS( a.get_string_at( 0 ), std::runtime_error );
    REQUIRE( a.get_type() == GC_type::VEC_REAL );
    CHECK( std::as_const( a ).get_vec_real() == vec_real_type{ 1, 2 } );
  }
  {
    GenericContainer a;
    a = true;
    CHECK_THROWS_AS( a.get_real_at( 0 ), std::runtime_error );
    REQUIRE( a.get_type() == GC_type::BOOL );
    CHECK( std::as_const( a ).get_bool() );
  }
  {
    GenericContainer a;
    a = "x";
    REQUIRE( a.get_type() == GC_type::STRING );
    CHECK( std::as_const( a ).get_string() == "x" );
  }
  {
    GenericContainer a;
    a["k"] = 1;
    CHECK_THROWS_AS( a.get_int_at( 0 ), std::runtime_error );
    CHECK( a.get_type() == GC_type::MAP );
  }
  {
    // an index past the end is still fine and still promotes
    GenericContainer a;
    a.set_vec_long( vec_long_type{ 1, 2, 3 } );
    CHECK_NOTHROW( a.get_int_at( 5 ) = 7 );
    REQUIRE( a.get_type() == GC_type::VECTOR );
    CHECK( a.get_num_elements() == 6 );
    CHECK( std::as_const( a )( 5 ).get_int() == 7 );
    CHECK( std::as_const( a )( 1 ).get_long() == 2 );
  }
}

// 5 ------------------------------------------------------------------------
TEST_CASE( "copyto_* with an output that aliases the container storage", "[regression2][aliasing]" )
{
  {
    GenericContainer gc;
    gc.set_vec_real( vec_real_type{ 1, 2, 3 } );
    gc.copyto_vec_real( gc.get_vec_real() );
    CHECK( std::as_const( gc ).get_vec_real() == vec_real_type{ 1, 2, 3 } );
  }
  {
    GenericContainer gc;
    gc.set_vec_int( vec_int_type{ 1, 2, 3 } );
    gc.copyto_vec_int( gc.get_vec_int() );
    CHECK( std::as_const( gc ).get_vec_int() == vec_int_type{ 1, 2, 3 } );
  }
  {
    GenericContainer gc;
    gc.set_vec_long( vec_long_type{ 1, 2, 3 } );
    gc.copyto_vec_long( gc.get_vec_long() );
    CHECK( std::as_const( gc ).get_vec_long() == vec_long_type{ 1, 2, 3 } );
  }
  {
    GenericContainer gc;
    gc.set_vec_complex( vec_complex_type{ { 1, 2 }, { 3, 4 } } );
    gc.copyto_vec_complex( gc.get_vec_complex() );
    CHECK( std::as_const( gc ).get_vec_complex() == vec_complex_type{ { 1, 2 }, { 3, 4 } } );
  }
  {
    GenericContainer gc;
    gc.set_vec_string( vec_string_type{ "a", "b" } );
    gc.copyto_vec_string( gc.get_vec_string() );
    CHECK( std::as_const( gc ).get_vec_string() == vec_string_type{ "a", "b" } );
  }
  {
    GenericContainer gc;
    gc.set_mat_int( 2, 2 );
    for ( std::size_t k{ 0 }; k < 4; ++k ) gc.get_mat_int()[k] = int_type( k + 1 );
    gc.copyto_mat_int( gc.get_mat_int() );
    CHECK( std::as_const( gc ).get_mat_int()( 1, 1 ) == 4 );
    CHECK( std::as_const( gc ).get_mat_int().num_rows() == 2 );
  }
  {
    GenericContainer gc;
    gc.set_mat_long( 2, 2 );
    for ( std::size_t k{ 0 }; k < 4; ++k ) gc.get_mat_long()[k] = long_type( k + 1 );
    gc.copyto_mat_long( gc.get_mat_long() );
    CHECK( std::as_const( gc ).get_mat_long()( 1, 1 ) == 4 );
  }
  {
    GenericContainer gc;
    gc.set_mat_real( 2, 2 );
    for ( std::size_t k{ 0 }; k < 4; ++k ) gc.get_mat_real()[k] = real_type( k + 1 );
    gc.copyto_mat_real( gc.get_mat_real() );
    CHECK( std::as_const( gc ).get_mat_real()( 1, 1 ) == 4 );
  }
  {
    GenericContainer gc;
    gc.set_mat_complex( 2, 2 );
    for ( std::size_t k{ 0 }; k < 4; ++k ) gc.get_mat_complex()[k] = complex_type( real_type( k + 1 ), 0 );
    gc.copyto_mat_complex( gc.get_mat_complex() );
    CHECK( std::as_const( gc ).get_mat_complex()( 1, 1 ) == complex_type( 4, 0 ) );
  }
}

TEST_CASE( "a throwing copyto_* leaves the output untouched", "[regression2][aliasing]" )
{
  GenericContainer gc;
  gc = "not a number";
  vec_real_type out{ 9, 8 };
  CHECK_THROWS_AS( gc.copyto_vec_real( out ), std::runtime_error );
  CHECK( out == vec_real_type{ 9, 8 } );
  mat_real_type m( 1, 1 );
  m( 0, 0 ) = 5;
  CHECK_THROWS_AS( gc.copyto_mat_real( m ), std::runtime_error );
  CHECK( m( 0, 0 ) == 5 );
}

// 6 ------------------------------------------------------------------------
TEST_CASE( "set(unsigned) behaves exactly like operator=", "[regression2][unsigned]" )
{
  GenericContainer a;
  a.set( 3000000000u );
  REQUIRE( a.get_type() == GC_type::LONG );
  CHECK( std::as_const( a ).get_long() == 3000000000LL );

  GenericContainer b;
  b = 3000000000u;
  CHECK( gc_test::gc_equal( a, b ) );

  GenericContainer c;
  c.set( 7u );
  REQUIRE( c.get_type() == GC_type::INTEGER );
  CHECK( std::as_const( c ).get_int() == 7 );

  GenericContainer d;
  d.set( ulong_type{ 5000000000ull } );
  REQUIRE( d.get_type() == GC_type::LONG );
  CHECK( std::as_const( d ).get_long() == 5000000000LL );

  GenericContainer e;
  e = 1;
  CHECK_THROWS_AS( e.set( std::numeric_limits<ulong_type>::max() ), std::runtime_error );
  CHECK( std::as_const( e ).get_int() == 1 );  // untouched when it throws
}

// 7 ------------------------------------------------------------------------
TEST_CASE( "matrix dimensions that overflow are rejected", "[regression2][bounds][matrix]" )
{
  std::size_t const big = std::size_t{ 1 } << 33;  // big * big wraps to 0
  CHECK_THROWS_AS( mat_real_type( big, big ), std::runtime_error );

  mat_int_type m( 2, 3 );
  CHECK_THROWS_AS( m.resize( big, big ), std::runtime_error );
  CHECK( m.num_rows() == 2 );
  CHECK( m.num_cols() == 3 );
  CHECK( m.size() == 6 );

  GenericContainer gc;
  CHECK_THROWS_AS( gc.get_real_at( big - 1, big - 1 ), std::runtime_error );
  CHECK_THROWS_AS( gc.get_int_at( big - 1, big - 1 ), std::runtime_error );
  CHECK_THROWS_AS( gc.set_mat_real( big, big ), std::runtime_error );

  // the empty matrix and normal sizes are unaffected
  CHECK_NOTHROW( mat_real_type( 0, big ) );
  CHECK_NOTHROW( mat_real_type( big, 0 ) );
  mat_real_type ok( 3, 4 );
  CHECK( ok.size() == 12 );
}

// 8 ------------------------------------------------------------------------
TEST_CASE( "dump of a const container is safe from several threads", "[regression2][threads]" )
{
  GenericContainer gc;
  gc["1 # first"]["x"] = 1;
  gc["2 ## second"]["y"] = 2.5;
  gc["3 # third"]       = "text";
  GenericContainer const & cgc = gc;

  std::ostringstream ref;
  cgc.dump( ref );
  std::string const expected = ref.str();
  REQUIRE( !expected.empty() );

  constexpr int          nthreads = 4;
  std::vector<std::string> out( nthreads );
  std::vector<std::thread> pool;
  for ( int t{ 0 }; t < nthreads; ++t )
  {
    pool.emplace_back(
      [&cgc, &out, t]()
      {
        for ( int k{ 0 }; k < 100; ++k )
        {
          std::ostringstream os;
          cgc.dump( os );
          out[std::size_t( t )] = os.str();
        }
      }
    );
  }
  for ( auto & th : pool ) th.join();
  for ( auto const & s : out ) CHECK( s == expected );
}

// 9 ------------------------------------------------------------------------
TEST_CASE( "promote_to_mat_complex names itself in its error", "[regression2][errors]" )
{
  GenericContainer gc;
  gc = "text";
  CHECK_THROWS_WITH( gc.promote_to_mat_complex(), ContainsSubstring( "promote_to_mat_complex" ) );
}
