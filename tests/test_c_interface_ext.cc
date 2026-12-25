//
// Tests for the extensions of the C API (GenericContainerInterface_C):
//   - 64 bit integers: GC_set_long, GC_push_long, GC_get_long64, GC_get_long_at_pos,
//     GC_get_int_at_coor, GC_get_long_at_coor
//   - map iteration: GC_has_next_key, GC_get_map_size
//   - GC_TypeCodes (return value of GC_get_type)
//   - GC_last_error
//   - GC_fill_for_test head reset, GC_push_vector_position bounds, GC_new/GC_select/
//     GC_push_map_position semantics, neutral values without an active container,
//     64 bit vector setters
// The paths without an active container, with NULL arguments and with the wrong
// element type are covered for every new function.
//

#include "GenericContainer/GenericContainer.hh"
#include "GenericContainer/GenericContainerInterface_C.h"

#include <catch2/catch_test_macros.hpp>

#include <climits>
#include <cmath>
#include <cstdint>
#include <limits>
#include <string>
#include <thread>
#include <vector>

using GC_namespace::GC_type;
using GC_namespace::GenericContainer;

namespace
{
  struct CGuard
  {
    std::string id;
    explicit CGuard( char const * name ) : id( name ) { REQUIRE( GC_new( id.c_str() ) == 0 ); }
    ~CGuard() { GC_delete( id.c_str() ); }
  };

  constexpr int64_t I64_MAX = std::numeric_limits<int64_t>::max();
  constexpr int64_t I64_MIN = std::numeric_limits<int64_t>::min();
  constexpr int64_t I32_MAX = std::numeric_limits<int32_t>::max();
  constexpr int64_t I32_MIN = std::numeric_limits<int32_t>::min();

  GenericContainer & root( char const * id ) { return *static_cast<GenericContainer *>( GC_mem_ptr( id ) ); }

  // Leaves the C API without an active container.
  void no_active_container()
  {
    REQUIRE( GC_new( "ext_tmp_active" ) == 0 );
    REQUIRE( GC_delete( "ext_tmp_active" ) == 0 );
  }

  std::vector<std::string> all_keys()
  {
    std::vector<std::string> keys;
    REQUIRE( GC_init_map_key() == 0 );
    while ( GC_has_next_key() == 1 )
    {
      char const * k = GC_get_next_key();
      REQUIRE( k != nullptr );
      keys.emplace_back( k );
    }
    return keys;
  }
}  // namespace

// ---------------------------------------------------------------------------
// 64 bit integers
// ---------------------------------------------------------------------------

TEST_CASE( "C API ext: GC_set_long / GC_get_long64 round trip at the int64 extremes", "[c_api_ext][long]" )
{
  CGuard g( "ext_long" );
  for ( int64_t const v : { int64_t{ 0 }, int64_t{ 1 }, int64_t{ -1 }, I32_MAX, I32_MAX + 1, I32_MIN, I32_MIN - 1, I64_MAX, I64_MIN, I64_MAX - 1, I64_MIN + 1 } )
  {
    INFO( "value = " << v );
    REQUIRE( GC_set_long( v ) == 0 );
    CHECK( GC_get_type() == GC_TYPE_LONG );
    CHECK( GC_get_long64() == v );
    CHECK( root( "ext_long" ).get_long() == v );
  }
}

TEST_CASE( "C API ext: GC_get_long64 widens int_type and rejects other types", "[c_api_ext][long]" )
{
  CGuard g( "ext_long_widen" );
  REQUIRE( GC_set_int( -7 ) == 0 );
  CHECK( GC_get_long64() == -7 );
  REQUIRE( GC_set_int( std::numeric_limits<int>::min() ) == 0 );
  CHECK( GC_get_long64() == I32_MIN );

  REQUIRE( GC_set_string( "x" ) == 0 );
  CHECK( GC_get_long64() == 0 );
  CHECK( std::string( GC_last_error() ).size() > 0 );
  // the failed getter does not modify the container
  CHECK( GC_get_type() == GC_TYPE_STRING );
  REQUIRE( GC_set_real( 3.0 ) == 0 );
  CHECK( GC_get_long64() == 0 );
  CHECK( GC_get_type() == GC_TYPE_REAL );
}

TEST_CASE( "C API ext: GC_push_long builds and promotes vectors without losing values", "[c_api_ext][long]" )
{
  CGuard g( "ext_push_long" );
  REQUIRE( GC_set_empty_vector_of_int() == 0 );
  REQUIRE( GC_push_int( 5 ) == 0 );
  CHECK( GC_get_type() == GC_TYPE_VEC_INTEGER );
  REQUIRE( GC_push_long( I64_MAX ) == 0 );
  CHECK( GC_get_type() == GC_TYPE_VEC_LONG );
  REQUIRE( GC_push_long( I64_MIN ) == 0 );
  REQUIRE( GC_push_int( -3 ) == 0 );
  REQUIRE( GC_get_vector_size() == 4 );
  CHECK( GC_get_long_at_pos( 0 ) == 5 );
  CHECK( GC_get_long_at_pos( 1 ) == I64_MAX );
  CHECK( GC_get_long_at_pos( 2 ) == I64_MIN );
  CHECK( GC_get_long_at_pos( 3 ) == -3 );
  // the real view of a long vector still works
  CHECK( GC_get_real_at_pos( 0 ) == 5.0 );
}

TEST_CASE( "C API ext: GC_push_long on an empty element starts a vector of long", "[c_api_ext][long]" )
{
  CGuard g( "ext_push_long_empty" );
  REQUIRE( GC_push_long( I32_MAX + 1 ) == 0 );
  CHECK( GC_get_type() == GC_TYPE_VEC_LONG );
  CHECK( GC_get_vector_size() == 1 );
  CHECK( GC_get_long_at_pos( 0 ) == I32_MAX + 1 );
}

TEST_CASE( "C API ext: GC_push_long in a generic vector, GC_get_long_at_pos reads its elements", "[c_api_ext][long]" )
{
  CGuard g( "ext_vector_long" );
  REQUIRE( GC_set_vector( 3 ) == 0 );
  REQUIRE( GC_push_vector_position( 0 ) == 0 );
  REQUIRE( GC_set_long( I64_MIN ) == 0 );
  REQUIRE( GC_pop_head() == 0 );
  REQUIRE( GC_push_vector_position( 1 ) == 0 );
  REQUIRE( GC_set_int( 12 ) == 0 );
  REQUIRE( GC_pop_head() == 0 );
  REQUIRE( GC_push_vector_position( 2 ) == 0 );
  REQUIRE( GC_set_string( "no" ) == 0 );
  REQUIRE( GC_pop_head() == 0 );

  CHECK( GC_get_type() == GC_TYPE_VECTOR );
  CHECK( GC_get_long_at_pos( 0 ) == I64_MIN );
  CHECK( GC_get_long_at_pos( 1 ) == 12 );
  CHECK( GC_get_long_at_pos( 2 ) == 0 );  // a string element is not an integer
  CHECK( GC_get_type() == GC_TYPE_VECTOR );
  CHECK( GC_get_vector_size() == 3 );

  // push_long onto a generic vector appends a long element
  REQUIRE( GC_push_long( I64_MAX ) == 0 );
  CHECK( GC_get_vector_size() == 4 );
  CHECK( GC_get_long_at_pos( 3 ) == I64_MAX );
}

TEST_CASE( "C API ext: GC_get_long_at_pos bad index and bad type", "[c_api_ext][long]" )
{
  CGuard g( "ext_long_pos_bad" );
  REQUIRE( GC_set_empty_vector_of_int() == 0 );
  REQUIRE( GC_push_int( 1 ) == 0 );
  CHECK( GC_get_long_at_pos( 0 ) == 1 );
  CHECK( GC_get_long_at_pos( 1 ) == 0 );
  CHECK( GC_get_long_at_pos( -1 ) == 0 );
  CHECK( GC_get_long_at_pos( std::numeric_limits<int>::min() ) == 0 );
  CHECK( GC_get_long_at_pos( std::numeric_limits<int>::max() ) == 0 );
  CHECK( GC_get_vector_size() == 1 );  // unchanged

  REQUIRE( GC_set_empty_vector_of_real() == 0 );
  REQUIRE( GC_push_real( 1.0 ) == 0 );
  CHECK( GC_get_long_at_pos( 0 ) == 0 );
  CHECK( GC_get_type() == GC_TYPE_VEC_REAL );
}

TEST_CASE( "C API ext: GC_push_long / GC_set_long on a wrong element report an error", "[c_api_ext][long]" )
{
  CGuard g( "ext_long_wrong" );
  REQUIRE( GC_set_map() == 0 );
  CHECK( GC_push_long( 1 ) != 0 );
  CHECK( GC_get_type() == GC_TYPE_MAP );
  CHECK( std::string( GC_last_error() ).size() > 0 );
  // set_long replaces whatever is there (as set_int does)
  CHECK( GC_set_long( 4 ) == 0 );
  CHECK( GC_get_type() == GC_TYPE_LONG );
}

TEST_CASE( "C API ext: matrices of int and long", "[c_api_ext][matrix]" )
{
  CGuard g( "ext_mat" );
  GenericContainer & gc = root( "ext_mat" );
  gc.set_mat_int( 2, 3 );
  for ( std::size_t i = 0; i < 2; ++i )
    for ( std::size_t j = 0; j < 3; ++j ) gc.get_int_at( i, j ) = static_cast<int>( 10 * i + j ) - 5;
  REQUIRE( GC_get_type() == GC_TYPE_MAT_INTEGER );
  CHECK( GC_get_matrix_num_rows() == 2 );
  CHECK( GC_get_matrix_num_cols() == 3 );
  for ( int i = 0; i < 2; ++i )
    for ( int j = 0; j < 3; ++j )
    {
      CHECK( GC_get_int_at_coor( i, j ) == 10 * i + j - 5 );
      CHECK( GC_get_long_at_coor( i, j ) == 10 * i + j - 5 );  // widened
    }
  CHECK( GC_get_int_at_coor( 2, 0 ) == 0 );
  CHECK( GC_get_int_at_coor( 0, 3 ) == 0 );
  CHECK( GC_get_int_at_coor( -1, 0 ) == 0 );
  CHECK( GC_get_long_at_coor( 0, -1 ) == 0 );
  CHECK( GC_get_long_at_coor( 5, 5 ) == 0 );

  gc.set_mat_long( 2, 2 );
  gc.get_long_at( 0, 0 ) = I64_MAX;
  gc.get_long_at( 1, 0 ) = I64_MIN;
  gc.get_long_at( 0, 1 ) = I32_MAX + 1;
  gc.get_long_at( 1, 1 ) = -1;
  REQUIRE( GC_get_type() == GC_TYPE_MAT_LONG );
  CHECK( GC_get_long_at_coor( 0, 0 ) == I64_MAX );
  CHECK( GC_get_long_at_coor( 1, 0 ) == I64_MIN );
  CHECK( GC_get_long_at_coor( 0, 1 ) == I32_MAX + 1 );
  CHECK( GC_get_long_at_coor( 1, 1 ) == -1 );
  // an int getter on a long matrix is a type error, not a truncation
  CHECK( GC_get_int_at_coor( 0, 0 ) == 0 );
  CHECK( GC_get_type() == GC_TYPE_MAT_LONG );

  gc.set_mat_real( 1, 1 );
  gc.get_real_at( 0, 0 ) = 2.0;
  CHECK( GC_get_int_at_coor( 0, 0 ) == 0 );
  CHECK( GC_get_long_at_coor( 0, 0 ) == 0 );
}

// ---------------------------------------------------------------------------
// map iteration
// ---------------------------------------------------------------------------

TEST_CASE( "C API ext: GC_has_next_key / GC_get_map_size with an empty key", "[c_api_ext][map]" )
{
  CGuard g( "ext_map_empty_key" );
  REQUIRE( GC_set_map() == 0 );
  for ( char const * k : { "b", "", "a" } )
  {
    REQUIRE( GC_push_map_position( k ) == 0 );
    REQUIRE( GC_set_int( 1 ) == 0 );
    REQUIRE( GC_pop_head() == 0 );
  }
  CHECK( GC_get_map_size() == 3 );
  CHECK( GC_has_next_key() == 0 );  // no iteration started yet

  REQUIRE( GC_init_map_key() == 0 );
  CHECK( GC_has_next_key() == 1 );
  std::vector<std::string> keys;
  while ( GC_has_next_key() == 1 ) keys.emplace_back( GC_get_next_key() );
  // the map is ordered: the empty key comes first and does not end the loop
  REQUIRE( keys.size() == 3 );
  CHECK( keys[0] == "" );
  CHECK( keys[1] == "a" );
  CHECK( keys[2] == "b" );
  CHECK( GC_has_next_key() == 0 );
  // exhausted: "" as before (pinned by tests/test_c_interface.cc), and stays 0
  CHECK( std::string( GC_get_next_key() ).empty() );
  CHECK( GC_has_next_key() == 0 );

  // restart
  CHECK( all_keys().size() == 3 );
}

TEST_CASE( "C API ext: GC_has_next_key / GC_get_map_size on an empty map", "[c_api_ext][map]" )
{
  CGuard g( "ext_map_none" );
  REQUIRE( GC_set_map() == 0 );
  CHECK( GC_get_map_size() == 0 );
  REQUIRE( GC_init_map_key() == 0 );
  CHECK( GC_has_next_key() == 0 );
  CHECK( all_keys().empty() );
}

TEST_CASE( "C API ext: map iteration is a snapshot, GC_get_map_size is live", "[c_api_ext][map]" )
{
  CGuard g( "ext_map_snapshot" );
  REQUIRE( GC_set_map() == 0 );
  REQUIRE( GC_push_map_position( "a" ) == 0 );
  REQUIRE( GC_set_int( 1 ) == 0 );
  REQUIRE( GC_pop_head() == 0 );
  REQUIRE( GC_init_map_key() == 0 );
  // grow the map during the iteration
  REQUIRE( GC_push_map_position( "z" ) == 0 );
  REQUIRE( GC_set_int( 2 ) == 0 );
  REQUIRE( GC_pop_head() == 0 );
  CHECK( GC_get_map_size() == 2 );
  CHECK( GC_has_next_key() == 1 );
  CHECK( std::string( GC_get_next_key() ) == "a" );
  CHECK( GC_has_next_key() == 0 );
  // replacing the map keeps the snapshot, the size is then an error
  REQUIRE( GC_init_map_key() == 0 );
  REQUIRE( GC_set_vector( 1 ) == 0 );
  CHECK( GC_get_map_size() == -1 );
  CHECK( GC_has_next_key() == 1 );
}

TEST_CASE( "C API ext: GC_get_map_size on a non-map reports an error", "[c_api_ext][map]" )
{
  CGuard g( "ext_map_bad" );
  CHECK( GC_get_map_size() == -1 );  // empty element
  CHECK( GC_get_type() == GC_TYPE_NOTYPE );  // not converted into a map
  REQUIRE( GC_set_empty_vector_of_int() == 0 );
  CHECK( GC_get_map_size() == -1 );
  CHECK( GC_get_type() == GC_TYPE_VEC_INTEGER );
  CHECK( std::string( GC_last_error() ).size() > 0 );
}

// ---------------------------------------------------------------------------
// no active container
// ---------------------------------------------------------------------------

TEST_CASE( "C API ext: every new function is safe without an active container", "[c_api_ext][noactive]" )
{
  no_active_container();
  CHECK( GC_set_long( 1 ) == GENERIC_CONTAINER_BAD_HEAD );
  CHECK( std::string( GC_last_error() ) == "no active container" );
  CHECK( GC_push_long( 1 ) == GENERIC_CONTAINER_BAD_HEAD );
  CHECK( GC_get_long64() == 0 );
  CHECK( GC_get_long_at_pos( 0 ) == 0 );
  CHECK( GC_get_int_at_coor( 0, 0 ) == 0 );
  CHECK( GC_get_long_at_coor( 0, 0 ) == 0 );
  CHECK( GC_get_map_size() == -1 );
  CHECK( GC_has_next_key() == -1 );
  CHECK( GC_get_type() == GC_TYPE_ERROR );
  CHECK( GC_get_type() == -1 );
  REQUIRE( GC_last_error() != nullptr );
}

// ---------------------------------------------------------------------------
// type codes
// ---------------------------------------------------------------------------

TEST_CASE( "C API ext: GC_get_type returns the GC_TypeCodes values", "[c_api_ext][type]" )
{
  CGuard g( "ext_types" );
  GenericContainer & gc = root( "ext_types" );
  CHECK( GC_get_type() == GC_TYPE_NOTYPE );

  struct Case
  {
    int         code;
    GC_type     type;
    char const *name;
  };
  auto check = [&]( Case const & c ) {
    INFO( "type = " << c.name );
    CHECK( gc.get_type() == c.type );
    CHECK( GC_get_type() == c.code );
    CHECK( GC_get_type() == static_cast<int>( c.type ) );
    CHECK( std::string( GC_get_type_name() ) == c.name );
  };

  REQUIRE( GC_set_bool( 1 ) == 0 );                check( { GC_TYPE_BOOL, GC_type::BOOL, "bool_type" } );
  REQUIRE( GC_set_int( 1 ) == 0 );                 check( { GC_TYPE_INTEGER, GC_type::INTEGER, "int_type" } );
  REQUIRE( GC_set_long( 1 ) == 0 );                check( { GC_TYPE_LONG, GC_type::LONG, "long_type" } );
  REQUIRE( GC_set_real( 1 ) == 0 );                check( { GC_TYPE_REAL, GC_type::REAL, "real_type" } );
  REQUIRE( GC_set_complex2( 1, 2 ) == 0 );         check( { GC_TYPE_COMPLEX, GC_type::COMPLEX, "complex_type" } );
  REQUIRE( GC_set_string( "s" ) == 0 );            check( { GC_TYPE_STRING, GC_type::STRING, "string_type" } );
  REQUIRE( GC_set_empty_vector_of_bool() == 0 );   check( { GC_TYPE_VEC_BOOL, GC_type::VEC_BOOL, "vec_bool_type" } );
  REQUIRE( GC_set_empty_vector_of_int() == 0 );    check( { GC_TYPE_VEC_INTEGER, GC_type::VEC_INTEGER, "vec_int_type" } );
  REQUIRE( GC_push_long( 1 ) == 0 );               check( { GC_TYPE_VEC_LONG, GC_type::VEC_LONG, "vec_long_type" } );
  REQUIRE( GC_set_empty_vector_of_real() == 0 );   check( { GC_TYPE_VEC_REAL, GC_type::VEC_REAL, "vec_real_type" } );
  REQUIRE( GC_set_empty_vector_of_complex() == 0 ); check( { GC_TYPE_VEC_COMPLEX, GC_type::VEC_COMPLEX, "vec_complex_type" } );
  REQUIRE( GC_set_empty_vector_of_string() == 0 ); check( { GC_TYPE_VEC_STRING, GC_type::VEC_STRING, "vec_string_type" } );
  REQUIRE( GC_set_empty_vector() == 0 );           check( { GC_TYPE_VECTOR, GC_type::VECTOR, "vector_type" } );
  REQUIRE( GC_set_map() == 0 );                    check( { GC_TYPE_MAP, GC_type::MAP, "map_type" } );
  gc.set_mat_int( 1, 1 );                          check( { GC_TYPE_MAT_INTEGER, GC_type::MAT_INTEGER, "mat_int_type" } );
  gc.set_mat_long( 1, 1 );                         check( { GC_TYPE_MAT_LONG, GC_type::MAT_LONG, "mat_long_type" } );
  gc.set_mat_real( 1, 1 );                         check( { GC_TYPE_MAT_REAL, GC_type::MAT_REAL, "mat_real_type" } );
  gc.set_mat_complex( 1, 1 );                      check( { GC_TYPE_MAT_COMPLEX, GC_type::MAT_COMPLEX, "mat_complex_type" } );

  // the codes not reachable through the C setters
  CHECK( GC_TYPE_NOTYPE == static_cast<int>( GC_type::NOTYPE ) );
  CHECK( GC_TYPE_POINTER == static_cast<int>( GC_type::POINTER ) );
  CHECK( GC_TYPE_VEC_POINTER == static_cast<int>( GC_type::VEC_POINTER ) );
}

// ---------------------------------------------------------------------------
// GC_last_error
// ---------------------------------------------------------------------------

TEST_CASE( "C API ext: GC_last_error is never NULL and names the failure", "[c_api_ext][error]" )
{
  CGuard g( "ext_err" );
  REQUIRE( GC_last_error() != nullptr );

  // NULL argument
  CHECK( GC_set_string( nullptr ) != 0 );
  CHECK( std::string( GC_last_error() ).find( "NULL" ) != std::string::npos );

  // caught C++ exception (the message is the one of the exception)
  REQUIRE( GC_set_string( "text" ) == 0 );
  CHECK( GC_get_int() == 0 );
  std::string const m1 = GC_last_error();
  CHECK( m1.size() > 0 );
  CHECK( m1.find( "NULL" ) == std::string::npos );

  // error code of the explorer (not an exception)
  CHECK( GC_push_map_position( "k" ) == GENERIC_CONTAINER_BAD_TYPE );
  CHECK( std::string( GC_last_error() ).find( "type" ) != std::string::npos );
  CHECK( GC_push_vector_position( 0 ) == GENERIC_CONTAINER_BAD_TYPE );

  // bad size, bad index
  CHECK( GC_set_vector( -1 ) != 0 );
  CHECK( std::string( GC_last_error() ).find( "negative" ) != std::string::npos );
  REQUIRE( GC_set_empty_vector_of_int() == 0 );
  CHECK( GC_push_vector_position( -2 ) != 0 );
  CHECK( std::string( GC_last_error() ).find( "negative" ) != std::string::npos );

  // popping the root
  CHECK( GC_pop_head() == GENERIC_CONTAINER_NO_DATA );
  CHECK( std::string( GC_last_error() ).size() > 0 );
}

TEST_CASE( "C API ext: a successful call does not clear GC_last_error", "[c_api_ext][error]" )
{
  CGuard g( "ext_err_keep" );
  CHECK( GC_set_int( 1 ) == 0 );
  CHECK( GC_set_string( nullptr ) != 0 );
  std::string const m = GC_last_error();
  REQUIRE( !m.empty() );
  CHECK( GC_set_int( 2 ) == 0 );
  CHECK( GC_get_int() == 2 );
  CHECK( std::string( GC_last_error() ) == m );
}

TEST_CASE( "C API ext: GC_last_error is per thread", "[c_api_ext][error]" )
{
  CGuard g( "ext_err_thread" );
  CHECK( GC_set_string( nullptr ) != 0 );
  REQUIRE( !std::string( GC_last_error() ).empty() );

  std::string seen = "unset";
  std::thread t( [&seen] { seen = GC_last_error(); } );  // reading only: no shared C API state is touched
  t.join();
  CHECK( seen.empty() );
  CHECK( !std::string( GC_last_error() ).empty() );
}

// ---------------------------------------------------------------------------
// head handling, bounds, lifecycle semantics
// ---------------------------------------------------------------------------

TEST_CASE( "C API ext: GC_fill_for_test resets a head that points into the old elements", "[c_api_ext][head]" )
{
  CGuard g( "ext_fill_head" );
  REQUIRE( GC_fill_for_test( "ext_fill_head" ) == 0 );
  REQUIRE( GC_push_vector_position( 2 ) == 0 );  // inside the map v[2]
  REQUIRE( GC_push_map_position( "pippo" ) == 0 );
  CHECK( GC_get_int() == 13 );

  // rebuilds the root: the old head would dangle (ASan: heap-use-after-free)
  REQUIRE( GC_fill_for_test( "ext_fill_head" ) == 0 );
  CHECK( GC_get_type() == GC_TYPE_VECTOR );
  CHECK( GC_get_vector_size() == 11 );
  REQUIRE( GC_push_vector_position( 4 ) == 0 );
  CHECK( GC_get_real() == 1.3 );
  CHECK( GC_pop_head() == 0 );
  CHECK( GC_pop_head() != 0 );  // back at the root, nothing left to pop
}

TEST_CASE( "C API ext: GC_push_vector_position rejects indexes beyond the end", "[c_api_ext][head]" )
{
  CGuard g( "ext_vec_pos" );
  REQUIRE( GC_set_vector( 3 ) == 0 );
  CHECK( GC_push_vector_position( INT_MAX ) != 0 );  // used to resize to 2^31 elements
  CHECK( std::string( GC_last_error() ).find( "beyond" ) != std::string::npos );
  CHECK( GC_push_vector_position( 4 ) != 0 );
  CHECK( GC_get_vector_size() == 3 );
  CHECK( GC_get_type() == GC_TYPE_VECTOR );  // the head did not move

  // pos == size appends exactly one element
  REQUIRE( GC_push_vector_position( 3 ) == 0 );
  REQUIRE( GC_set_int( 7 ) == 0 );
  REQUIRE( GC_pop_head() == 0 );
  CHECK( GC_get_vector_size() == 4 );
  CHECK( GC_get_int_at_pos( 3 ) == 7 );
}

TEST_CASE( "C API ext: GC_new on an existing id keeps it, GC_select on an unknown id creates it", "[c_api_ext][lifecycle]" )
{
  CGuard g( "ext_lifecycle" );
  REQUIRE( GC_set_int( 42 ) == 0 );
  REQUIRE( GC_new( "ext_lifecycle" ) == 0 );
  CHECK( GC_get_int() == 42 );

  REQUIRE( GC_select( "ext_lifecycle_unknown" ) == 0 );
  CHECK( GC_get_type() == GC_TYPE_NOTYPE );
  REQUIRE( GC_set_int( 1 ) == 0 );
  CHECK( GC_delete( "ext_lifecycle_unknown" ) == 0 );
  REQUIRE( GC_select( "ext_lifecycle" ) == 0 );
  CHECK( GC_get_int() == 42 );
}

TEST_CASE( "C API ext: GC_push_map_position creates a missing key", "[c_api_ext][map]" )
{
  CGuard g( "ext_map_create" );
  REQUIRE( GC_set_map() == 0 );
  CHECK( GC_get_map_size() == 0 );
  REQUIRE( GC_push_map_position( "new_key" ) == 0 );
  CHECK( GC_get_type() == GC_TYPE_NOTYPE );
  REQUIRE( GC_set_real( 1.5 ) == 0 );
  REQUIRE( GC_pop_head() == 0 );
  CHECK( GC_get_map_size() == 1 );
}

// ---------------------------------------------------------------------------
// neutral values without an active container
// ---------------------------------------------------------------------------

TEST_CASE( "C API ext: getters without an active container return the documented neutral values", "[c_api_ext][noactive]" )
{
  no_active_container();
  CHECK( GC_get_bool() == 0 );
  CHECK( GC_get_int() == 0 );
  CHECK( GC_get_long() == 0 );
  CHECK( std::isnan( GC_get_real() ) );
  CHECK( std::isnan( GC_get_complex_re() ) );
  CHECK( std::isnan( GC_get_complex_im() ) );
  c_complex_type const c = GC_get_complex();
  CHECK( std::isnan( c.real ) );
  CHECK( std::isnan( c.imag ) );
  CHECK( std::isnan( GC_get_real_at_pos( 0 ) ) );
  CHECK( std::isnan( GC_get_complex_real_at_pos( 0 ) ) );
  CHECK( std::isnan( GC_get_complex_imag_at_pos( 0 ) ) );
  CHECK( std::isnan( GC_get_complex_at_pos( 0 ).real ) );
  CHECK( std::isnan( GC_get_real_at_coor( 0, 0 ) ) );
  CHECK( std::isnan( GC_get_complex_real_at_coor( 0, 0 ) ) );
  CHECK( std::isnan( GC_get_complex_imag_at_coor( 0, 0 ) ) );
  CHECK( std::isnan( GC_get_complex_at_coor( 0, 0 ).imag ) );

  REQUIRE( GC_get_string() != nullptr );
  CHECK( std::string( GC_get_string() ).empty() );
  REQUIRE( GC_get_string_at_pos( 0 ) != nullptr );
  CHECK( std::string( GC_get_string_at_pos( 0 ) ).empty() );
  REQUIRE( GC_get_next_key() != nullptr );
  CHECK( std::string( GC_get_next_key() ).empty() );
  REQUIRE( GC_get_type_name() != nullptr );
  CHECK( std::string( GC_get_type_name() ).empty() );
}

// ---------------------------------------------------------------------------
// 64 bit vectors
// ---------------------------------------------------------------------------

TEST_CASE( "C API ext: GC_set_vector_of_long / GC_set_empty_vector_of_long", "[c_api_ext][long]" )
{
  CGuard g( "ext_vec_long" );
  int64_t const a[4] = { I64_MIN, -1, I32_MAX + 1, I64_MAX };
  REQUIRE( GC_set_vector_of_long( a, 4 ) == 0 );
  CHECK( GC_get_type() == GC_TYPE_VEC_LONG );
  REQUIRE( GC_get_vector_size() == 4 );
  for ( int i = 0; i < 4; ++i ) CHECK( GC_get_long_at_pos( i ) == a[i] );

  REQUIRE( GC_set_vector_of_long( nullptr, 0 ) == 0 );
  CHECK( GC_get_vector_size() == 0 );
  CHECK( GC_set_vector_of_long( nullptr, 1 ) != 0 );
  CHECK( GC_set_vector_of_long( a, -1 ) != 0 );

  REQUIRE( GC_set_empty_vector_of_long() == 0 );
  CHECK( GC_get_type() == GC_TYPE_VEC_LONG );
  REQUIRE( GC_push_long( I64_MAX ) == 0 );
  CHECK( GC_get_long_at_pos( 0 ) == I64_MAX );

  no_active_container();
  CHECK( GC_set_vector_of_long( a, 4 ) == GENERIC_CONTAINER_BAD_HEAD );
  CHECK( GC_set_empty_vector_of_long() == GENERIC_CONTAINER_BAD_HEAD );
}
