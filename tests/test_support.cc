/*--------------------------------------------------------------------------*\
 |  Characterization tests: from_file dispatch and misc support behavior.   |
 |  Fixtures live under examples/.                                          |
\*--------------------------------------------------------------------------*/

#include "gc_test_utils.hh"

#include <catch2/catch_test_macros.hpp>

#include <filesystem>

using namespace GC_namespace;

namespace
{
  static std::filesystem::path
  fixture_path( char const * name )
  {
    return std::filesystem::path( __FILE__ ).parent_path().parent_path() / "examples" / name;
  }
}

TEST_CASE( "from_file dispatches on extension", "[support]" )
{
  // ".json", ".yaml"/".yml" and ".toml" are all compiled straight into the
  // core library (GENERIC_CONTAINER_ENABLE_JSON/YAML/TOML, default ON -- see
  // CMakeLists.txt), so from_file() dispatches each of them to its parser.
  GenericContainer gc;
  CHECK( gc.from_file( fixture_path( "test.json" ).string() ) );
  CHECK_FALSE( gc.empty() );

  GenericContainer gy;
  CHECK( gy.from_file( fixture_path( "test.yml" ).string() ) );
  CHECK_FALSE( gy.empty() );

  GenericContainer gt;
  CHECK( gt.from_file( fixture_path( "test.toml" ).string() ) );
  CHECK_FALSE( gt.empty() );
}

TEST_CASE( "from_file returns false for missing file or unknown extension", "[support]" )
{
  GenericContainer gc;
  CHECK_FALSE( gc.from_file( fixture_path( "does_not_exist.json" ).string() ) );
  CHECK_FALSE( gc.from_file( fixture_path( "example07_data.txt" ).string() ) );  // no handler for .txt
}
