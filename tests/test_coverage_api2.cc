// Tests for the functions that tests/test_coverage_api.cc does not reach:
// the null `where` overloads of the map getters, mat_type move/copy for every
// element type, and the JSON writer for integer matrices and pointers.

#include "gc_test_utils.hh"
#include "GenericContainer/GenericContainerInterface_json.hh"
#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>
#include <complex>
#include <string>
#include <utility>

using namespace GC_namespace;

namespace
{
  GenericContainer make_map()
  {
    GenericContainer gc;
    gc[ "b" ]  = true;
    gc[ "i" ]  = 7;
    gc[ "r" ]  = 2.5;
    gc[ "s" ]  = "text";
    gc[ "vr" ] = vec_real_type{ 1.0, 2.0 };
    gc[ "vc" ] = vec_complex_type{ { 1.0, 2.0 } };
    gc[ "vs" ] = vec_string_type{ "x", "y" };
    return gc;
  }
}  // namespace

TEST_CASE( "map getters accept a null where, with one key or a list of keys", "[coverage2][map]" )
{
  GenericContainer const gc{ make_map() };
  vec_string_type const  miss_b{ "missing", "b" };

  CHECK( gc.get_map_bool( miss_b, nullptr ) == true );
  CHECK( gc.get_map_int( vec_string_type{ "missing", "i" }, nullptr ) == 7 );
  CHECK( gc.get_map_number( vec_string_type{ "missing", "r" }, nullptr ) == 2.5 );
  CHECK( gc.get_map_number( vec_string_type{ "missing", "r" } ) == 2.5 );

  CHECK( gc.get_map_string( "s", nullptr ) == "text" );
  CHECK( gc.get_map_string( vec_string_type{ "missing", "s" }, nullptr ) == "text" );
  CHECK( gc.get_map_vec_real( "vr", nullptr ) == vec_real_type{ 1.0, 2.0 } );
  CHECK( gc.get_map_vec_real( vec_string_type{ "missing", "vr" }, nullptr ) == vec_real_type{ 1.0, 2.0 } );
  CHECK( gc.get_map_vec_complex( "vc", nullptr ).at( 0 ) == complex_type( 1.0, 2.0 ) );
  CHECK( gc.get_map_vec_complex( vec_string_type{ "missing", "vc" }, nullptr ).size() == 1 );
  CHECK( gc.get_map_vec_string( "vs", nullptr ) == vec_string_type{ "x", "y" } );
  CHECK( gc.get_map_vec_string( vec_string_type{ "missing", "vs" }, nullptr ) == vec_string_type{ "x", "y" } );

  // no key of the list exists: an error, also with a null where
  CHECK_THROWS_AS( gc.get_map_string( vec_string_type{ "none", "nada" }, nullptr ), std::runtime_error );
  CHECK_THROWS_AS( gc.get_map_vec_real( "none", nullptr ), std::runtime_error );
}

TEMPLATE_TEST_CASE( "mat_type move leaves the source empty, copy keeps both", "[coverage2][mat]",
                    int_type, long_type, real_type, complex_type )
{
  mat_type<TestType> a( 2, 3 );
  for ( std::size_t j{ 0 }; j < 3; ++j )
    for ( std::size_t i{ 0 }; i < 2; ++i ) a( i, j ) = static_cast<TestType>( static_cast<int>( 1 + i + 2 * j ) );

  mat_type<TestType> copy;
  copy = a;  // copy assignment
  CHECK( copy == a );

  mat_type<TestType> moved( std::move( a ) );  // move constructor
  CHECK( moved == copy );
  CHECK( a.num_rows() == 0 );  // NOLINT(bugprone-use-after-move): the moved-from state is specified
  CHECK( a.num_cols() == 0 );
  CHECK( a.empty() );

  mat_type<TestType> target( 1, 1 );
  target = std::move( moved );  // move assignment
  CHECK( target == copy );
  CHECK( moved.num_rows() == 0 );  // NOLINT(bugprone-use-after-move)
}

TEST_CASE( "JSON writer for integer matrices and pointers", "[coverage2][json]" )
{
  GenericContainer gc;
  mat_int_type &   mi{ gc[ "mi" ].set_mat_int( 2, 2 ) };
  mi( 0, 0 ) = 1;
  mi( 1, 0 ) = 2;
  mi( 0, 1 ) = 3;
  mi( 1, 1 ) = 4;
  mat_long_type & ml{ gc[ "ml" ].set_mat_long( 1, 2 ) };
  ml( 0, 0 )      = 5'000'000'000LL;
  ml( 0, 1 )      = -6;

  GenericContainer back;
  REQUIRE( back.from_json( gc.to_json() ) );
  // values survive (64-bit values that fit in 32 bits may come back narrower)
  CHECK( back( "mi" ).get_type() == GC_type::MAT_INTEGER );
  CHECK( back( "mi" ).get_int_at( 1, 0 ) == 2 );
  CHECK( back( "mi" ).get_int_at( 0, 1 ) == 3 );
  CHECK( back( "ml" ).get_long_at( 0, 0 ) == 5'000'000'000LL );
  CHECK( back( "ml" ).get_long_at( 0, 1 ) == -6 );

  int              x{ 0 };
  GenericContainer p;
  p[ "p" ].set_pointer( &x );
  p[ "vp" ].set_vec_pointer( 2 );
  std::string const text{ p.to_json() };
  CHECK( text.find( "0x" ) != std::string::npos );  // pointers are written as hexadecimal text
}
