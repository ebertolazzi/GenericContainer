/*--------------------------------------------------------------------------*\
 |  Characterization tests: the FFI wrapper (opaque handles, scalar access).|
 |  Its C ABI is frozen through the modernization.                          |
\*--------------------------------------------------------------------------*/

#include "GenericContainer/GenericContainer.hh"
#include "GenericContainer/GenericContainer_ffi.h"

#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <limits>
#include <string>

using GC_namespace::GC_type;
using GC_namespace::GenericContainer;

TEST_CASE( "FFI scalar round trips through a handle", "[ffi]" )
{
  gc_handle_t h = gc_new();
  REQUIRE( h != nullptr );

  gc_set_bool( h, 1 );
  CHECK( gc_get_bool( h ) == 1 );
  CHECK( gc_type( h ) == static_cast<int>( GC_type::BOOL ) );

  gc_set_int32( h, -7 );
  CHECK( gc_get_int32( h ) == -7 );

  gc_set_int64( h, int64_t{ 1 } << 40 );
  CHECK( gc_get_int64( h ) == ( int64_t{ 1 } << 40 ) );
  gc_set_int64( h, std::numeric_limits<int64_t>::min() );
  CHECK( gc_get_int64( h ) == std::numeric_limits<int64_t>::min() );

  gc_set_real( h, 2.5 );
  CHECK( gc_get_real( h ) == 2.5 );

  gc_set_string( h, "ffi" );
  CHECK( std::string( gc_get_string( h ) ) == "ffi" );
  CHECK( std::string( gc_type_name( h ) ) == "string_type" );
  CHECK( std::string( gc_last_error() ).empty() );

  gc_free( h );
}

TEST_CASE( "FFI gc_set_string rejects NULL and leaves the value alone", "[ffi]" )
{
  gc_handle_t h = gc_new();
  REQUIRE( h != nullptr );
  gc_set_string( h, "keep" );
  gc_set_string( h, nullptr );
  CHECK( std::string( gc_last_error() ).find( "null" ) != std::string::npos );
  CHECK( std::string( gc_get_string( h ) ) == "keep" );
  gc_free( h );
}

TEST_CASE( "FFI reports type errors through gc_last_error", "[ffi]" )
{
  gc_handle_t h = gc_new();
  REQUIRE( h != nullptr );
  gc_set_string( h, "text" );

  CHECK( gc_get_int32( h ) == 0 );
  CHECK( std::string( gc_last_error() ) != "" );
  CHECK( gc_get_real( h ) == 0.0 );
  CHECK( std::string( gc_last_error() ) != "" );
  CHECK( static_cast<GenericContainer *>( h )->get_type() == GC_type::STRING );  // not modified

  gc_free( h );
}

TEST_CASE( "FFI null handles are safe", "[ffi]" )
{
  CHECK_NOTHROW( gc_set_int32( nullptr, 1 ) );
  CHECK( std::string( gc_last_error() ) != "" );
  CHECK( gc_get_int32( nullptr ) == 0 );
  CHECK( gc_get_int64( nullptr ) == 0 );
  CHECK( gc_get_real( nullptr ) == 0.0 );
  CHECK( std::string( gc_get_string( nullptr ) ).empty() );
  CHECK( gc_type( nullptr ) == -1 );
  CHECK( std::string( gc_type_name( nullptr ) ).empty() );
  CHECK_NOTHROW( gc_free( nullptr ) );
}
