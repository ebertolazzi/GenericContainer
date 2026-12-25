/*--------------------------------------------------------------------------*\
 |  Regression tests: YAML and TOML bridges (to_yaml/from_yaml,             |
 |  to_toml/from_toml). Each case failed before the corresponding fix.      |
\*--------------------------------------------------------------------------*/

#include "gc_test_utils.hh"

#include "GenericContainer/GenericContainerInterface_toml.hh"
#include "GenericContainer/GenericContainerInterface_yaml.hh"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <string_view>

using namespace GC_namespace;
using gc_test::gc_equal;

namespace
{
  GenericContainer yaml_roundtrip( GenericContainer const & g )
  {
    GenericContainer  r;
    std::string const y = g.to_yaml();
    INFO( y );
    REQUIRE( r.from_yaml( y ) );
    return r;
  }

  GenericContainer toml_roundtrip( GenericContainer const & g )
  {
    GenericContainer  r;
    std::string const t = g.to_toml();
    INFO( t );
    REQUIRE( r.from_toml( t ) );
    return r;
  }

  bool is_empty_vector( GenericContainer const & g )
  {
    return g.get_type() == GC_type::VECTOR && g.get_num_elements() == 0;
  }

  GenericContainer const & at( GenericContainer const & g, char const * key ) { return g( key ); }

  std::string deep_flow( char const open, char const close, std::size_t const depth )
  {
    return std::string( depth, open ) + std::string( depth, close );
  }
}  // namespace

// ===========================================================================
// YAML
// ===========================================================================

// 1 ------------------------------------------------------------------------
TEST_CASE( "YAML empty typed vectors are written as [] and parse back", "[regression][yaml]" )
{
  GenericContainer g;
  g["vb"].set_vec_bool( vec_bool_type{} );
  g["vi"].set_vec_int( vec_int_type{} );
  g["vl"].set_vec_long( vec_long_type{} );
  g["vr"].set_vec_real( vec_real_type{} );
  g["vc"].set_vec_complex( vec_complex_type{} );
  g["vs"].set_vec_string( vec_string_type{} );
  g["after"] = 5;

  std::string const y = g.to_yaml();
  CHECK( y.find( "[ ]" ) == std::string::npos );
  CHECK( y.find( ": []" ) != std::string::npos );

  GenericContainer r = yaml_roundtrip( g );
  REQUIRE( r.get_type() == GC_type::MAP );
  for ( char const * k : { "vb", "vi", "vl", "vr", "vc", "vs" } )
  {
    INFO( k );
    CHECK( is_empty_vector( at( r, k ) ) );
  }
  CHECK( at( r, "after" ).get_int() == 5 );

  // non empty ones keep their type
  GenericContainer h;
  h["vi"].set_vec_int( vec_int_type{ 1, 2, 3 } );
  h["vs"].set_vec_string( vec_string_type{ "a", "b" } );
  GenericContainer rh = yaml_roundtrip( h );
  CHECK( at( rh, "vi" ).get_type() == GC_type::VEC_INTEGER );
  CHECK( at( rh, "vs" ).get_type() == GC_type::VEC_STRING );
}

TEST_CASE( "YAML matrix with zero rows or zero columns gives a parsable document", "[regression][yaml]" )
{
  GenericContainer g;
  g["m0r"].set_mat_real( 0, 3 );
  g["m0c"].set_mat_real( 3, 0 );
  g["x"] = 1;
  GenericContainer r;
  std::string const y = g.to_yaml();
  INFO( y );
  REQUIRE( r.from_yaml( y ) );
  CHECK( at( r, "x" ).get_int() == 1 );
  // the shape of a matrix without entries is kept by the `{ $mat_real: [ nrows, ncols ] }` tag
  REQUIRE( at( r, "m0r" ).get_type() == GC_type::MAT_REAL );
  CHECK( at( r, "m0r" ).num_rows() == 0 );
  CHECK( at( r, "m0r" ).num_cols() == 3 );
  REQUIRE( at( r, "m0c" ).get_type() == GC_type::MAT_REAL );
  CHECK( at( r, "m0c" ).num_rows() == 3 );
  CHECK( at( r, "m0c" ).num_cols() == 0 );
}

// 2 ------------------------------------------------------------------------
TEST_CASE( "YAML strings with control characters round trip", "[regression][yaml]" )
{
  std::string all;
  for ( int c{ 1 }; c < 0x20; ++c ) all += static_cast<char>( c );
  all += static_cast<char>( 0x7F );
  all += std::string( "tail" );

  GenericContainer g;
  g["all"] = all;
  g["with_nul"] = std::string( "a\0b", 3 );
  g["ff"]  = std::string( "x\fy" );
  g["esc"] = std::string( "\x1b[0m" );
  g["vs"].set_vec_string( vec_string_type{ "p\fq", std::string( "\0", 1 ), "\x7f" } );
  g[std::string( "k\x01\f" )] = 1;  // control characters in a key

  GenericContainer r = yaml_roundtrip( g );
  CHECK( at( r, "all" ).get_string() == all );
  CHECK( at( r, "with_nul" ).get_string() == std::string( "a\0b", 3 ) );
  CHECK( at( r, "ff" ).get_string() == "x\fy" );
  CHECK( at( r, "esc" ).get_string() == "\x1b[0m" );
  REQUIRE( at( r, "vs" ).get_type() == GC_type::VEC_STRING );
  CHECK( at( r, "vs" ).get_vec_string()[0] == "p\fq" );
  CHECK( at( r, "vs" ).get_vec_string()[1] == std::string( "\0", 1 ) );
  CHECK( at( r, "vs" ).get_vec_string()[2] == "\x7f" );
  CHECK( at( r, std::string( "k\x01\f" ).c_str() ).get_int() == 1 );
}

TEST_CASE( "string_escape escapes every control character", "[regression][yaml]" )
{
  auto esc = []( std::string const & s )
  {
    std::ostringstream os;
    string_escape( os, s );
    return os.str();
  };
  CHECK( esc( "\f" ) == "\"\\f\"" );
  CHECK( esc( "\x1b" ) == "\"\\e\"" );
  CHECK( esc( std::string( 1, '\0' ) ) == "\"\\x00\"" );
  CHECK( esc( "\x01" ) == "\"\\x01\"" );
  CHECK( esc( "\x1f" ) == "\"\\x1F\"" );
  CHECK( esc( "\x7f" ) == "\"\\x7F\"" );
  CHECK( esc( "a\"b\\c\n" ) == "\"a\\\"b\\\\c\\n\"" );  // unchanged cases
  CHECK( esc( "caf\xc3\xa9" ) == "\"caf\xc3\xa9\"" );    // UTF-8 bytes are not control characters
}

// 3 ------------------------------------------------------------------------
TEST_CASE( "YAML pointers are written as quoted strings", "[regression][yaml]" )
{
  GenericContainer g;
  g["p"] = reinterpret_cast<void *>( 0x1234 );
  g["vp"].set_vec_pointer( 2 );
  g["vp"].get_vec_pointer()[0] = reinterpret_cast<void *>( 0xAB );
  g["vp"].get_vec_pointer()[1] = reinterpret_cast<void *>( 0x10 );

  std::string const y = g.to_yaml();
  CHECK( y.find( "\"0x1234\"" ) != std::string::npos );

  GenericContainer r = yaml_roundtrip( g );
  REQUIRE( at( r, "p" ).get_type() == GC_type::STRING );
  CHECK( at( r, "p" ).get_string() == "0x1234" );
  REQUIRE( at( r, "vp" ).get_type() == GC_type::VEC_STRING );
  CHECK( at( r, "vp" ).get_vec_string()[0] == "0xab" );
  CHECK( at( r, "vp" ).get_vec_string()[1] == "0x10" );

  GenericContainer e;
  e["vp"].set_vec_pointer( 0 );
  CHECK( is_empty_vector( at( yaml_roundtrip( e ), "vp" ) ) );
}

// 4 ------------------------------------------------------------------------
TEST_CASE( "from_yaml accepts scalar keys that are not strings", "[regression][yaml]" )
{
  GenericContainer r;
  REQUIRE( r.from_yaml( std::string( "1: a\ntrue: x\n~: y\n2.5: z\n-7: w\nplain: v\n" ) ) );
  REQUIRE( r.get_type() == GC_type::MAP );
  CHECK( r.get_map().size() == 6 );
  CHECK( at( r, "1" ).get_string() == "a" );
  CHECK( at( r, "true" ).get_string() == "x" );
  CHECK( at( r, "null" ).get_string() == "y" );
  CHECK( at( r, "2.5" ).get_string() == "z" );
  CHECK( at( r, "-7" ).get_string() == "w" );
  CHECK( at( r, "plain" ).get_string() == "v" );

  // flow mapping, nested
  GenericContainer f;
  REQUIRE( f.from_yaml( std::string( "m: { 1: a, 2: b }\n" ) ) );
  CHECK( at( at( f, "m" ), "2" ).get_string() == "b" );

  // a non scalar key cannot be a GenericContainer key: clean failure, target untouched
  GenericContainer k;
  k["keep"] = 1;
  CHECK_FALSE( k.from_yaml( std::string( "{ [1, 2]: x }\n" ) ) );
  CHECK( at( k, "keep" ).get_int() == 1 );
}

// 5 ------------------------------------------------------------------------
TEST_CASE( "YAML empty vector and empty map keep their type", "[regression][yaml]" )
{
  GenericContainer g;
  g["v"].set_vector( 0 );
  g["m"].set_map();
  g["nested"].set_vector( 2 );
  g["nested"][0].set_map();
  g["nested"][1].set_vector( 0 );

  std::string const y = g.to_yaml();
  CHECK( y.find( "null" ) == std::string::npos );

  GenericContainer r = yaml_roundtrip( g );
  CHECK( is_empty_vector( at( r, "v" ) ) );
  REQUIRE( at( r, "m" ).get_type() == GC_type::MAP );
  CHECK( at( r, "m" ).get_map().empty() );
  REQUIRE( at( r, "nested" ).get_type() == GC_type::VECTOR );
  REQUIRE( at( r, "nested" ).get_vector().size() == 2 );
  REQUIRE( at( r, "nested" ).get_vector()[0].get_type() == GC_type::MAP );
  CHECK( at( r, "nested" ).get_vector()[0].get_map().empty() );
  CHECK( is_empty_vector( at( r, "nested" ).get_vector()[1] ) );

  // roots
  GenericContainer rv;
  rv.set_vector( 0 );
  CHECK( is_empty_vector( yaml_roundtrip( rv ) ) );
  GenericContainer rm;
  rm.set_map();
  GenericContainer rm2 = yaml_roundtrip( rm );
  REQUIRE( rm2.get_type() == GC_type::MAP );
  CHECK( rm2.get_map().empty() );

  // hand written documents
  GenericContainer h;
  REQUIRE( h.from_yaml( std::string( "a: []\nb: {}\n" ) ) );
  CHECK( is_empty_vector( at( h, "a" ) ) );
  CHECK( at( h, "b" ).get_type() == GC_type::MAP );
}

// 6 ------------------------------------------------------------------------
TEST_CASE( "from_yaml limits the nesting depth", "[regression][yaml][limits]" )
{
  GenericContainer ok;
  REQUIRE( ok.from_yaml( std::string( "a: " ) + deep_flow( '[', ']', 100 ) + "\n" ) );

  GenericContainer deep;
  deep["keep"] = 1;
  CHECK_FALSE( deep.from_yaml( std::string( "a: " ) + deep_flow( '[', ']', 5000 ) + "\n" ) );
  CHECK( at( deep, "keep" ).get_int() == 1 );  // untouched on failure

  // fkYAML itself overflows the stack on ~100000 nested brackets: rejected on the text
  GenericContainer huge;
  CHECK_FALSE( huge.from_yaml( std::string( "a: " ) + deep_flow( '[', ']', 300000 ) + "\n" ) );
  CHECK_FALSE( huge.from_yaml( std::string( 300000, '[' ) ) );

  // brackets inside quoted scalars and comments do not count
  GenericContainer quoted;
  REQUIRE( quoted.from_yaml( "a: \"" + std::string( 2000, '[' ) + "\"\nb: '" + std::string( 2000, '{' ) +
                             "'\nc: 1 # " + std::string( 2000, '[' ) + "\n" ) );
  CHECK( at( quoted, "a" ).get_string().size() == 2000 );
  CHECK( at( quoted, "c" ).get_int() == 1 );

  GenericContainer deepmap;
  std::string      doc;
  for ( int i{ 0 }; i < 2000; ++i ) doc += "{a: ";
  doc += "1";
  for ( int i{ 0 }; i < 2000; ++i ) doc += "}";
  CHECK_FALSE( deepmap.from_yaml( doc ) );
}

TEST_CASE( "from_yaml rejects alias expansion bombs without materialising them", "[regression][yaml][limits]" )
{
  // 9 levels of 9 aliases: 9^9 = 387'420'489 leaves if fully expanded
  std::string doc = "l0: &l0 [x, x, x, x, x, x, x, x, x]\n";
  for ( int i{ 1 }; i < 9; ++i )
  {
    doc += "l" + std::to_string( i ) + ": &l" + std::to_string( i ) + " [";
    for ( int k{ 0 }; k < 9; ++k ) doc += std::string( k ? ", " : "" ) + "*l" + std::to_string( i - 1 );
    doc += "]\n";
  }
  GenericContainer g;
  g["keep"] = 2;
  CHECK_FALSE( g.from_yaml( doc ) );
  CHECK( at( g, "keep" ).get_int() == 2 );

  // a modest, legitimate use of aliases still works
  GenericContainer ok;
  REQUIRE( ok.from_yaml( std::string( "a: &x [1, 2]\nb: *x\nc: *x\n" ) ) );
  CHECK( at( ok, "b" ).get_vec_int()[1] == 2 );
  CHECK( at( ok, "c" ).get_vec_int()[0] == 1 );
}

// ===========================================================================
// TOML
// ===========================================================================

// 7 ------------------------------------------------------------------------
TEST_CASE( "TOML strings with newlines and quotes round trip", "[regression][toml]" )
{
  GenericContainer g;
  g["lead"]    = std::string( "\nabc" );
  g["mid"]     = std::string( "a\n\nb" );
  g["crlf"]    = std::string( "a\r\nb" );
  g["triple"]  = std::string( "x'''y" );
  g["triple2"] = std::string( "'''" );
  g["tq"]      = std::string( "\"\"\"\n'''\n" );
  g["tab"]     = std::string( "a\tb" );
  g["trail"]   = std::string( "abc\n" );
  g["vs"].set_vec_string( vec_string_type{ "\nz", "p'''q" } );

  GenericContainer r = toml_roundtrip( g );
  for ( auto const & [k, v] : g.get_map() )
  {
    INFO( "key " << k );
    if ( v.get_type() == GC_type::STRING ) CHECK( at( r, k.c_str() ).get_string() == v.get_string() );
  }
  REQUIRE( at( r, "vs" ).get_type() == GC_type::VEC_STRING );
  CHECK( at( r, "vs" ).get_vec_string()[0] == "\nz" );
  CHECK( at( r, "vs" ).get_vec_string()[1] == "p'''q" );
}

// 8 ------------------------------------------------------------------------
TEST_CASE( "TOML complex numbers keep their type", "[regression][toml]" )
{
  GenericContainer g;
  g["c"] = complex_type( 1.5, -2.0 );
  g["vc"].set_vec_complex( vec_complex_type{ complex_type( 1, 2 ), complex_type( -3.5, 0 ), complex_type( 0, 4 ) } );
  g["vc1"].set_vec_complex( vec_complex_type{ complex_type( 7, -8 ) } );
  g["vc0"].set_vec_complex( vec_complex_type{} );
  g["vr"].set_vec_real( vec_real_type{ 1.5, 2.5 } );  // must not be confused with a complex
  g["mc"].set_mat_complex( 1, 2 );
  g["mc"].get_mat_complex()( 0, 0 ) = complex_type( 1, -1 );
  g["mc"].get_mat_complex()( 0, 1 ) = complex_type( -2, 2 );

  std::string const t = g.to_toml();
  INFO( t );
  GenericContainer r = toml_roundtrip( g );
  REQUIRE( at( r, "c" ).get_type() == GC_type::COMPLEX );
  CHECK( at( r, "c" ).get_complex() == complex_type( 1.5, -2.0 ) );
  REQUIRE( at( r, "vc" ).get_type() == GC_type::VEC_COMPLEX );
  CHECK( at( r, "vc" ).get_vec_complex() == std::as_const( g )( "vc" ).get_vec_complex() );
  REQUIRE( at( r, "vc1" ).get_type() == GC_type::VEC_COMPLEX );
  CHECK( at( r, "vc1" ).get_vec_complex()[0] == complex_type( 7, -8 ) );
  REQUIRE( at( r, "vc0" ).get_type() == GC_type::VEC_COMPLEX );
  CHECK( at( r, "vc0" ).get_vec_complex().empty() );
  CHECK( at( r, "vr" ).get_type() == GC_type::VEC_REAL );
  CHECK( at( r, "mc" ).get_type() == GC_type::MAT_COMPLEX );

  // a complex inside a heterogeneous vector
  GenericContainer v;
  v["list"].set_vector( 2 );
  v["list"][0] = "s";
  v["list"][1] = complex_type( 2, 3 );
  GenericContainer rv = toml_roundtrip( v );
  REQUIRE( at( rv, "list" ).get_type() == GC_type::VECTOR );
  CHECK( at( rv, "list" ).get_vector()[1].get_type() == GC_type::COMPLEX );

  // malformed tag tables stay ordinary maps
  GenericContainer m;
  REQUIRE( m.from_toml( std::string( "a = { \"$complex\" = [1.0] }\nb = { \"$complex\" = [1.0, \"x\"] }\n" ) ) );
  CHECK( at( m, "a" ).get_type() == GC_type::MAP );
  CHECK( at( m, "b" ).get_type() == GC_type::MAP );
}

// 9 ------------------------------------------------------------------------
TEST_CASE( "TOML empty array reads back as an empty VECTOR", "[regression][toml]" )
{
  GenericContainer r;
  REQUIRE( r.from_toml( std::string( "a = []\n" ) ) );
  CHECK( is_empty_vector( at( r, "a" ) ) );

  // documented limitation: the element type of an empty typed vector is not recorded
  GenericContainer g;
  g["vr"].set_vec_real( vec_real_type{} );
  g["vi"].set_vec_int( vec_int_type{} );
  g["vs"].set_vec_string( vec_string_type{} );
  GenericContainer rg = toml_roundtrip( g );
  CHECK( is_empty_vector( at( rg, "vr" ) ) );
  CHECK( is_empty_vector( at( rg, "vi" ) ) );
  CHECK( is_empty_vector( at( rg, "vs" ) ) );

  GenericContainer e;
  e["v"].set_vector( 0 );
  CHECK( is_empty_vector( at( toml_roundtrip( e ), "v" ) ) );
}

// 10 -----------------------------------------------------------------------
TEST_CASE( "to_toml fails on an empty value inside a vector", "[regression][toml]" )
{
  GenericContainer g;
  g["list"].set_vector( 3 );
  g["list"][0] = 1;
  g["list"][2] = 3;  // element 1 stays NOTYPE: skipping it would shift the indices
  std::ostringstream os;
  os << "BEFORE";
  CHECK_FALSE( g.to_toml( os ) );
  CHECK( os.str() == "BEFORE" );  // nothing written on failure

  // nested deeper
  GenericContainer d;
  d["a"].set_vector( 1 );
  d["a"][0].set_map();
  d["a"][0]["b"].set_vector( 2 );
  d["a"][0]["b"][0] = 1;
  std::ostringstream os2;
  CHECK_FALSE( d.to_toml( os2 ) );
  CHECK( os2.str().empty() );

  // the string overload and the free wrapper do not hand out a partial document
  CHECK( g.to_toml().empty() );
  std::string res{ "unchanged?" };
  GC_to_TOML( g, res );
  CHECK( res.empty() );

  // NOTYPE map values are still omitted (key absent), as before
  GenericContainer m;
  m["a"];
  m["b"] = 1;
  std::ostringstream os3;
  CHECK( m.to_toml( os3 ) );
  GenericContainer r;
  REQUIRE( r.from_toml( os3.str() ) );
  CHECK_FALSE( r.exists( "a" ) );
  CHECK( at( r, "b" ).get_int() == 1 );
}

// 11 -----------------------------------------------------------------------
TEST_CASE( "to_toml fails when the root is not a map", "[regression][toml]" )
{
  auto const check_fail = []( GenericContainer const & g )
  {
    std::ostringstream os;
    CHECK_FALSE( g.to_toml( os ) );
    CHECK( os.str().empty() );
  };
  GenericContainer s;
  s = 42;
  check_fail( s );
  GenericContainer str;
  str = std::string( "x" );
  check_fail( str );
  GenericContainer v;
  v.set_vec_int( vec_int_type{ 1, 2 } );
  check_fail( v );
  GenericContainer gv;
  gv.set_vector( 1 );
  gv[0] = 1;
  check_fail( gv );
  GenericContainer mat;
  mat.set_mat_real( 1, 1 );
  check_fail( mat );

  // maps are fine; an empty (NOTYPE) root is the empty document
  GenericContainer m;
  m.set_map();
  std::ostringstream os;
  CHECK( m.to_toml( os ) );
  GenericContainer e;
  std::ostringstream oe;
  CHECK( e.to_toml( oe ) );
  CHECK( oe.str().empty() );
}

// ===========================================================================
// both
// ===========================================================================

// 12 -----------------------------------------------------------------------
TEST_CASE( "from_yaml replaces the content and leaves it untouched on failure", "[regression][yaml]" )
{
  GenericContainer g;
  g["old"] = 1;
  REQUIRE( g.from_yaml( std::string( "a: 2\n" ) ) );
  CHECK_FALSE( g.exists( "old" ) );
  CHECK( at( g, "a" ).get_int() == 2 );

  // a document of a different shape replaces too
  REQUIRE( g.from_yaml( std::string( "[1, 2, 3]\n" ) ) );
  CHECK( g.get_type() == GC_type::VEC_INTEGER );

  GenericContainer h;
  h["old"] = 1;
  CHECK_FALSE( h.from_yaml( std::string( "a: [1, 2\nb: : :\n" ) ) );
  REQUIRE( h.get_type() == GC_type::MAP );
  CHECK( h.get_map().size() == 1 );
  CHECK( at( h, "old" ).get_int() == 1 );

  // failure in the middle of the conversion (second key is not a scalar)
  GenericContainer k;
  k["old"] = 1;
  CHECK_FALSE( k.from_yaml( std::string( "a: 1\n[1]: 2\n" ) ) );
  CHECK( k.get_map().size() == 1 );
  CHECK( at( k, "old" ).get_int() == 1 );
}

TEST_CASE( "from_toml replaces the content and leaves it untouched on failure", "[regression][toml]" )
{
  GenericContainer g;
  g["old"] = 1;
  REQUIRE( g.from_toml( std::string( "a = 2\n" ) ) );
  CHECK_FALSE( g.exists( "old" ) );
  CHECK( at( g, "a" ).get_int() == 2 );

  GenericContainer h;
  h["old"] = 1;
  CHECK_FALSE( h.from_toml( std::string( "a = [1, 2\nb = = 3\n" ) ) );
  REQUIRE( h.get_type() == GC_type::MAP );
  CHECK( h.get_map().size() == 1 );
  CHECK( at( h, "old" ).get_int() == 1 );
}

// 13 -----------------------------------------------------------------------
TEST_CASE( "file_YAML_to_GC / file_TOML_to_GC honour the length of the string_view", "[regression][yaml][toml]" )
{
  namespace fs         = std::filesystem;
  fs::path const dir   = fs::temp_directory_path();
  fs::path const yaml  = dir / "gc_regression_yt.yml";
  fs::path const toml  = dir / "gc_regression_yt.toml";
  { std::ofstream( yaml ) << "a: 7\n"; }
  { std::ofstream( toml ) << "a = 8\n"; }

  // the view is not NUL terminated: the characters after it must not be part of the name
  std::string const ysrc = yaml.string() + "_not_part_of_the_name";
  std::string const tsrc = toml.string() + "_not_part_of_the_name";
  std::string_view const yv( ysrc.data(), yaml.string().size() );
  std::string_view const tv( tsrc.data(), toml.string().size() );

  GenericContainer gy;
  CHECK( file_YAML_to_GC( yv, gy ) );
  CHECK( at( gy, "a" ).get_int() == 7 );
  GenericContainer gt;
  CHECK( file_TOML_to_GC( tv, gt ) );
  CHECK( at( gt, "a" ).get_int() == 8 );

  GenericContainer none;
  CHECK_FALSE( file_YAML_to_GC( std::string_view( "/nonexistent/dir/x.yml" ), none ) );
  CHECK_FALSE( file_TOML_to_GC( std::string_view( "/nonexistent/dir/x.toml" ), none ) );

  std::error_code ec;
  fs::remove( yaml, ec );
  fs::remove( toml, ec );
}
