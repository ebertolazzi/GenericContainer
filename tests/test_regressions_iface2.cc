//
// Regression tests, second round on the interfaces (Lua stand-alone REPL, C API,
// FFI layer). Each case failed (crash, ASan report or wrong result) before the
// corresponding fix.
//

#include "GenericContainer/GenericContainer.hh"
#include "GenericContainer/GenericContainerInterface_C.h"
#include "GenericContainer/GenericContainer_ffi.h"

#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <string>

#ifdef GENERIC_CONTAINER_TEST_HAS_LUA
#include "GenericContainer/GenericContainerInterface_lua.hh"

#include <csignal>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>

#if !defined( _WIN32 )
#include <unistd.h>
#endif
#endif

// -----------------------------------------------------------------------------
//  C API / FFI
// -----------------------------------------------------------------------------

TEST_CASE( "C API: GC_get_type_name() records the 'no active container' error", "[iface2][c_api]" )
{
  REQUIRE( GC_new( "reg_iface2_tn" ) == 0 );
  REQUIRE( GC_delete( "reg_iface2_tn" ) == 0 ); // the active container goes away
  REQUIRE( GC_new( nullptr ) != 0 );            // leave a different message in the buffer
  REQUIRE( std::string( GC_last_error() ) != "no active container" );

  char const * name = GC_get_type_name();
  REQUIRE( name != nullptr );
  CHECK( std::string( name ).empty() );
  CHECK( std::string( GC_last_error() ) == "no active container" );
}

TEST_CASE( "FFI: gc_get_int64() widens a 32 bit INTEGER like GC_get_long64()", "[iface2][ffi]" )
{
  gc_handle_t h = gc_new();
  REQUIRE( h != nullptr );

  gc_set_int32( h, -123456 );
  REQUIRE( std::string( gc_last_error() ).empty() );
  CHECK( gc_get_int64( h ) == -123456 );
  CHECK( std::string( gc_last_error() ).empty() );

  gc_set_int64( h, INT64_C( 5000000000 ) );
  CHECK( gc_get_int64( h ) == INT64_C( 5000000000 ) );
  CHECK( std::string( gc_last_error() ).empty() );

  // other types are still rejected, with an error
  gc_set_real( h, 1.5 );
  CHECK( gc_get_int64( h ) == 0 );
  CHECK( !std::string( gc_last_error() ).empty() );

  gc_free( h );
}

// -----------------------------------------------------------------------------
//  Lua stand-alone interpreter
// -----------------------------------------------------------------------------

#ifdef GENERIC_CONTAINER_TEST_HAS_LUA

using GC_namespace::LuaInterpreter;

namespace
{
  void custom_sigint_handler( int ) {}
}  // namespace

TEST_CASE( "lua: interactive() preserves the SIGINT handler of the caller", "[iface2][lua][interactive]" )
{
  auto const previous = std::signal( SIGINT, &custom_sigint_handler );
  REQUIRE( previous != SIG_ERR );

  {
    LuaInterpreter lua;
    char const *   argv[]     = { "lua", "-e", "x = 1", nullptr };
    char const *   messages[] = { nullptr };
    REQUIRE( lua.interactive( 3, argv, messages, "> " ) == 0 );
  }

  auto const after = std::signal( SIGINT, previous ); // restore the original one too
  CHECK( after == &custom_sigint_handler );
}

#if !defined( _WIN32 )
// The REPL clears the Lua stack for every line (loadline): the prompt must not
// live on it, or a garbage collection frees the string printf() is about to read
// (use after free, reported by ASan).
TEST_CASE( "lua: interactive() REPL prompt survives garbage collection", "[iface2][lua][interactive]" )
{
  // captured output: in the temp directory, removed at scope exit (also on failure)
  struct TmpFile
  {
    std::string path;
    ~TmpFile()
    {
      std::error_code ec;
      std::filesystem::remove( path, ec );
    }
  } tmp_file{ ( std::filesystem::temp_directory_path() / ( "reg_iface2_repl_" + std::to_string( static_cast<long>( getpid() ) ) + ".txt" ) ).string() };
  std::string const & tmp = tmp_file.path;
  int in_pipe[2];
  REQUIRE( pipe( in_pipe ) == 0 );
  std::string const script = "collectgarbage()\ncollectgarbage()\n1\n";
  REQUIRE( write( in_pipe[1], script.data(), script.size() ) == static_cast<ssize_t>( script.size() ) );
  close( in_pipe[1] ); // EOF after the script

  std::fflush( stdout );
  int const saved_in  = dup( 0 );
  int const saved_out = dup( 1 );
  REQUIRE( saved_in >= 0 );
  REQUIRE( saved_out >= 0 );
  FILE * out = std::freopen( tmp.c_str(), "w", stdout );
  REQUIRE( out != nullptr );
  REQUIRE( dup2( in_pipe[0], 0 ) == 0 );
  close( in_pipe[0] );
  std::clearerr( stdin );

  int status = -1;
  {
    LuaInterpreter lua;
    std::string    prompt( "REGIFACE2_PROMPT_WITH_A_LONG_TEXT> " );
    char const *   argv[]     = { "lua", "-i", nullptr };
    char const *   messages[] = { nullptr };
    status                    = lua.interactive( 2, argv, messages, prompt.c_str() );
  }

  std::fflush( stdout );
  dup2( saved_out, 1 );
  dup2( saved_in, 0 );
  close( saved_out );
  close( saved_in );
  std::clearerr( stdin );
  std::clearerr( stdout );

  std::ifstream     f( tmp );
  std::string const text( ( std::istreambuf_iterator<char>( f ) ), std::istreambuf_iterator<char>() );
  f.close();

  CHECK( status == 0 );
  std::size_t count = 0;
  for ( std::size_t pos = text.find( "REGIFACE2_PROMPT_WITH_A_LONG_TEXT> " ); pos != std::string::npos;
        pos             = text.find( "REGIFACE2_PROMPT_WITH_A_LONG_TEXT> ", pos + 1 ) )
    ++count;
  CHECK( count >= 3 ); // one per line read (3 lines) plus the final EOF prompt
}
#endif  // !_WIN32

#endif  // GENERIC_CONTAINER_TEST_HAS_LUA

//
// EOF: test_regressions_iface2.cc
//
