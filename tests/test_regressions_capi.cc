//
// Regression tests for the C API (GenericContainerInterface_C) and the FFI layer
// (GenericContainer_ffi). Each case failed (crash, ASan report or wrong result)
// before the corresponding fix.
//

#include "GenericContainer/GenericContainer.hh"
#include "GenericContainer/GenericContainerInterface_C.h"
#include "GenericContainer/GenericContainer_ffi.h"

#include <catch2/catch_test_macros.hpp>

#include <string>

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
}  // namespace

TEST_CASE( "C API: NULL strings are rejected, not dereferenced", "[regression][c_api]" )
{
  CGuard g( "reg_capi_null" );
  CHECK( GC_set_string( nullptr ) != 0 );
  auto * gc = static_cast<GenericContainer *>( GC_mem_ptr( "reg_capi_null" ) );
  CHECK( gc->get_type() == GC_type::NOTYPE );

  char const * one[] = { "a" };
  REQUIRE( GC_set_vector_of_string( one, 1 ) == 0 );
  CHECK( GC_push_string( nullptr ) != 0 );
  CHECK( GC_get_vector_size() == 1 );
}

TEST_CASE( "C API: map key iteration survives destruction of the map", "[regression][c_api]" )
{
  CGuard g( "reg_capi_iter" );
  REQUIRE( GC_set_map() == 0 );
  REQUIRE( GC_push_map_position( "a" ) == 0 );
  REQUIRE( GC_set_int( 1 ) == 0 );
  REQUIRE( GC_pop_head() == 0 );
  REQUIRE( GC_push_map_position( "b" ) == 0 );
  REQUIRE( GC_set_int( 2 ) == 0 );
  REQUIRE( GC_pop_head() == 0 );

  REQUIRE( GC_init_map_key() == 0 );
  // replace the map being iterated: the old iterator-based code read freed memory
  REQUIRE( GC_set_vector( 3 ) == 0 );
  char const * k1 = GC_get_next_key();
  REQUIRE( k1 != nullptr );
  CHECK( std::string( k1 ) == "a" );
  char const * k2 = GC_get_next_key();
  REQUIRE( k2 != nullptr );
  CHECK( std::string( k2 ) == "b" );
  char const * done = GC_get_next_key();
  REQUIRE( done != nullptr );
  CHECK( std::string( done ).empty() );
}

TEST_CASE( "C API: popping at the root keeps the explorer usable", "[regression][c_api]" )
{
  CGuard g( "reg_capi_pop" );
  CHECK( GC_pop_head() != 0 );  // already at the root
  CHECK( GC_set_int( 7 ) == 0 );
  CHECK( GC_get_int() == 7 );
  CHECK( GC_reset_head() == 0 );
  CHECK( GC_get_int() == 7 );
}

TEST_CASE( "C API: scalar getters do not create values on an empty node", "[regression][c_api]" )
{
  CGuard g( "reg_capi_getters" );
  REQUIRE( GC_set_map() == 0 );
  REQUIRE( GC_push_map_position( "x" ) == 0 );
  (void) GC_get_long();
  (void) GC_get_real();
  (void) GC_get_complex_re();
  (void) GC_get_complex_im();
  (void) GC_get_complex();
  REQUIRE( GC_pop_head() == 0 );

  auto * gc = static_cast<GenericContainer *>( GC_mem_ptr( "reg_capi_getters" ) );
  CHECK( ( *gc )( "x" ).get_type() == GC_type::NOTYPE );

  // values of the right type are still read
  REQUIRE( GC_push_map_position( "x" ) == 0 );
  REQUIRE( GC_set_real( 2.5 ) == 0 );
  CHECK( GC_get_real() == 2.5 );
}

TEST_CASE( "FFI: getters on an empty container report an error and do not modify it", "[regression][ffi]" )
{
  gc_handle_t h = gc_new();
  REQUIRE( h != nullptr );
  auto * gc = static_cast<GenericContainer *>( h );

  CHECK( gc_get_int32( h ) == 0 );
  CHECK( std::string( gc_last_error() ).size() > 0 );
  (void) gc_get_int64( h );
  (void) gc_get_real( h );
  (void) gc_get_bool( h );
  (void) gc_get_string( h );
  CHECK( gc->get_type() == GC_type::NOTYPE );

  gc_set_int32( h, 5 );
  CHECK( gc_get_int32( h ) == 5 );
  CHECK( std::string( gc_last_error() ).empty() );
  gc_free( h );
}
