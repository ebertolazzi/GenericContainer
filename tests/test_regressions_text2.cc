/*--------------------------------------------------------------------------*\
 |  Regression tests: text-format bridges, second review round.             |
 |  JSON depth guard, NaN/Inf, complex, invalid UTF-8; YAML pre-scan guard  |
 |  and key collisions; TOML depth; GC_to_TOML/GC_to_YAML return values;    |
 |  matrices without entries. The deep-nesting cases only check that the    |
 |  guards trigger: they must never crash the test binary.                  |
\*--------------------------------------------------------------------------*/

#include "gc_test_utils.hh"

#include "GenericContainer/GenericContainerInterface_json.hh"
#include "GenericContainer/GenericContainerInterface_nlohmann.hh"
#include "GenericContainer/GenericContainerInterface_toml.hh"
#include "GenericContainer/GenericContainerInterface_yaml.hh"

#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>

#include <cmath>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <string>

using namespace GC_namespace;

namespace
{
  constexpr double inf = std::numeric_limits<double>::infinity();
  constexpr double qnan = std::numeric_limits<double>::quiet_NaN();

  GenericContainer json_roundtrip( GenericContainer const & g )
  {
    std::string const t = g.to_json();
    INFO( t );
    GenericContainer r;
    REQUIRE( r.from_json( t ) );
    return r;
  }

  GenericContainer yaml_roundtrip( GenericContainer const & g )
  {
    std::string const t = g.to_yaml();
    INFO( t );
    GenericContainer r;
    REQUIRE( r.from_yaml( t ) );
    return r;
  }

  GenericContainer toml_roundtrip( GenericContainer const & g )
  {
    std::string const t = g.to_toml();
    INFO( t );
    GenericContainer r;
    REQUIRE( r.from_toml( t ) );
    return r;
  }

  std::string repeat( std::string const & s, std::size_t n )
  {
    std::string r;
    r.reserve( s.size() * n );
    for ( std::size_t i{ 0 }; i < n; ++i ) r += s;
    return r;
  }
}  // namespace

// ---------------------------------------------------------------------------
// JSON depth guard
// ---------------------------------------------------------------------------
TEST_CASE( "JSON nesting deeper than 512 is rejected, not a stack overflow", "[regression][json][depth]" )
{
  GenericContainer g;
  g["keep"] = 1;

  SECTION( "10^6 nested arrays" )
  {
    std::string const doc = std::string( 1'000'000, '[' ) + std::string( 1'000'000, ']' );
    CHECK_FALSE( g.from_json( doc ) );
    CHECK( g( "keep" ).get_int() == 1 );  // untouched on failure
  }
  SECTION( "10^5 nested objects" )
  {
    std::string doc;
    for ( int i{ 0 }; i < 100'000; ++i ) doc += "{\"a\":";
    doc += "1";
    doc += std::string( 100'000, '}' );
    CHECK_FALSE( g.from_json( doc ) );
  }
  SECTION( "the adapter throws a std::runtime_error" )
  {
    std::string const doc = std::string( 600, '[' ) + std::string( 600, ']' );
    auto const        j   = nlohmann::json::parse( doc );
    CHECK_THROWS_AS( [&] { return j.get<GenericContainer>(); }(), std::runtime_error );
  }
  SECTION( "the limit is 512 levels" )
  {
    auto const ok = [&]( std::size_t d ) { return g.from_json( std::string( d, '[' ) + "1" + std::string( d, ']' ) ); };
    CHECK( ok( 500 ) );
    CHECK( ok( 512 ) );
    CHECK_FALSE( ok( 520 ) );
    CHECK_FALSE( ok( 2000 ) );
  }
}

// ---------------------------------------------------------------------------
// JSON NaN / Inf, complex, -0.0
// ---------------------------------------------------------------------------
TEST_CASE( "JSON NaN and Inf are not written as null", "[regression][json]" )
{
  GenericContainer g;
  g["n"]  = qnan;
  g["p"]  = inf;
  g["m"]  = -inf;
  g["z"]  = -0.0;
  g["pi"] = 3.141592653589793;
  auto & v = g["v"].set_vec_real( 4 );
  v[0] = qnan;
  v[1] = inf;
  v[2] = -inf;
  v[3] = -0.0;
  auto & M = g["M"].set_mat_real( 2, 2 );
  M( 0, 0 ) = qnan;
  M( 1, 0 ) = inf;
  M( 0, 1 ) = -inf;
  M( 1, 1 ) = 0.1;

  std::string const text = g.to_json();
  CHECK( text.find( "null" ) == std::string::npos );

  GenericContainer r = json_roundtrip( g );
  REQUIRE( r( "n" ).get_type() == GC_type::REAL );
  CHECK( std::isnan( r( "n" ).get_real() ) );
  CHECK( r( "p" ).get_real() == inf );
  CHECK( r( "m" ).get_real() == -inf );
  CHECK( r( "z" ).get_real() == 0.0 );
  CHECK( std::signbit( r( "z" ).get_real() ) );
  CHECK( r( "pi" ).get_real() == 3.141592653589793 );
  REQUIRE( r( "v" ).get_type() == GC_type::VEC_REAL );
  auto const & rv = r( "v" ).get_vec_real();
  CHECK( std::isnan( rv[0] ) );
  CHECK( rv[1] == inf );
  CHECK( rv[2] == -inf );
  CHECK( std::signbit( rv[3] ) );
  REQUIRE( r( "M" ).get_type() == GC_type::MAT_REAL );
  auto const & rM = r( "M" ).get_mat_real();
  CHECK( std::isnan( rM( 0, 0 ) ) );
  CHECK( rM( 1, 0 ) == inf );
  CHECK( rM( 0, 1 ) == -inf );
  CHECK( rM( 1, 1 ) == 0.1 );
}

TEST_CASE( "JSON complex numbers keep type, full precision, sign of zero and NaN", "[regression][json]" )
{
  double const a = 0.1 + 0.2;  // needs 17 digits
  GenericContainer g;
  g["c"]  = complex_type( a, -1.0 / 3.0 );
  g["z"]  = complex_type( -0.0, -0.0 );
  g["nf"] = complex_type( 1.5, qnan );
  g["if"] = complex_type( -inf, inf );
  auto & vc = g["vc"].set_vec_complex( 2 );
  vc[0] = complex_type( 1.0, -2.0 );
  vc[1] = complex_type( 0.0, 3.5 );
  auto & Mc = g["Mc"].set_mat_complex( 2, 2 );
  for ( std::size_t j{ 0 }; j < 2; ++j )
    for ( std::size_t i{ 0 }; i < 2; ++i ) Mc( i, j ) = complex_type( double( i ) + 0.5, double( j ) - 1.0 / 7.0 );

  std::string const text = g.to_json();
  CHECK( text.find( "$complex" ) != std::string::npos );

  GenericContainer r = json_roundtrip( g );
  REQUIRE( r( "c" ).get_type() == GC_type::COMPLEX );
  CHECK( r( "c" ).get_complex() == complex_type( a, -1.0 / 3.0 ) );  // bit exact
  REQUIRE( r( "z" ).get_type() == GC_type::COMPLEX );
  CHECK( std::signbit( r( "z" ).get_complex().real() ) );
  CHECK( std::signbit( r( "z" ).get_complex().imag() ) );
  CHECK( r( "nf" ).get_complex().real() == 1.5 );
  CHECK( std::isnan( r( "nf" ).get_complex().imag() ) );
  CHECK( r( "if" ).get_complex().real() == -inf );
  CHECK( r( "if" ).get_complex().imag() == inf );
  REQUIRE( r( "vc" ).get_type() == GC_type::VEC_COMPLEX );
  CHECK( r( "vc" ).get_vec_complex()[0] == complex_type( 1.0, -2.0 ) );
  CHECK( r( "vc" ).get_vec_complex()[1] == complex_type( 0.0, 3.5 ) );
  REQUIRE( r( "Mc" ).get_type() == GC_type::MAT_COMPLEX );
  CHECK( r( "Mc" ).get_mat_complex() == Mc );
}

TEST_CASE( "JSON malformed tag objects stay ordinary maps", "[regression][json]" )
{
  GenericContainer r;
  REQUIRE( r.from_json( std::string( R"({"a":{"$complex":"x"},"b":{"$complex":[1,2,3]},"c":{"$real":"foo"},)"
                                     R"("d":{"$mat_real":[2,2]},"e":{"$complex":[1,2],"x":1}})" ) ) );
  for ( char const * k : { "a", "b", "c", "d", "e" } ) CHECK( r( k ).get_type() == GC_type::MAP );
  REQUIRE( r.from_json( std::string( R"({"a":{"$complex":[1,2]},"b":{"$complex":[1,"-inf"]},"c":{"$real":"inf"}})" ) ) );
  CHECK( r( "a" ).get_complex() == complex_type( 1, 2 ) );
  CHECK( r( "b" ).get_complex().imag() == -inf );
  CHECK( r( "c" ).get_real() == inf );
}

// ---------------------------------------------------------------------------
// JSON invalid UTF-8
// ---------------------------------------------------------------------------
TEST_CASE( "to_json does not leak nlohmann::type_error on invalid UTF-8", "[regression][json]" )
{
  std::string const bad = "ab\xff\xfe" "cd\xc3";  // invalid bytes, truncated sequence
  GenericContainer  g;
  g["s"]         = bad;
  g[bad]         = 1;
  g["vs"].set_vec_string( vec_string_type{ "ok", bad } );

  std::string text;
  REQUIRE_NOTHROW( text = g.to_json() );
  CHECK( text.find( "\xEF\xBF\xBD" ) != std::string::npos );  // U+FFFD

  std::string via_helper;
  REQUIRE_NOTHROW( GC_to_JSON( g, via_helper ) );
  CHECK( via_helper == text );

  std::ostringstream os;
  REQUIRE_NOTHROW( g.to_json( os, "> " ) );

  GenericContainer r;
  REQUIRE( r.from_json( text ) );
  CHECK( r( "s" ).get_string() == "ab\xEF\xBF\xBD\xEF\xBF\xBD" "cd\xEF\xBF\xBD" );
  CHECK( r( "vs" ).get_type() == GC_type::VEC_STRING );
}

// ---------------------------------------------------------------------------
// Matrices without entries
// ---------------------------------------------------------------------------
TEST_CASE( "matrices with 0 rows or 0 columns keep their shape", "[regression][json][yaml][toml]" )
{
  GenericContainer g;
  g["ir"].set_mat_int( 0, 3 );
  g["ic"].set_mat_int( 3, 0 );
  g["lr"].set_mat_long( 0, 2 );
  g["rr"].set_mat_real( 0, 3 );
  g["rc"].set_mat_real( 4, 0 );
  g["zz"].set_mat_real( 0, 0 );
  g["cr"].set_mat_complex( 0, 5 );
  g["cc"].set_mat_complex( 2, 0 );
  g["full"].set_mat_real( 2, 2 );

  auto check = [&]( GenericContainer const & r )
  {
    struct Case { char const * k; GC_type t; std::size_t nr, nc; };
    for ( Case const & c : { Case{ "ir", GC_type::MAT_INTEGER, 0, 3 }, Case{ "ic", GC_type::MAT_INTEGER, 3, 0 },
                             Case{ "lr", GC_type::MAT_LONG, 0, 2 }, Case{ "rr", GC_type::MAT_REAL, 0, 3 },
                             Case{ "rc", GC_type::MAT_REAL, 4, 0 }, Case{ "zz", GC_type::MAT_REAL, 0, 0 },
                             Case{ "cr", GC_type::MAT_COMPLEX, 0, 5 }, Case{ "cc", GC_type::MAT_COMPLEX, 2, 0 },
                             Case{ "full", GC_type::MAT_REAL, 2, 2 } } )
    {
      INFO( c.k );
      REQUIRE( r( c.k ).get_type() == c.t );
      CHECK( r( c.k ).num_rows() == c.nr );
      CHECK( r( c.k ).num_cols() == c.nc );
    }
  };
  SECTION( "json" ) { check( json_roundtrip( g ) ); }
  SECTION( "yaml" ) { check( yaml_roundtrip( g ) ); }
  SECTION( "toml" ) { check( toml_roundtrip( g ) ); }
  SECTION( "hostile dimensions in the tag are not allocated" )
  {
    GenericContainer r;
    REQUIRE( r.from_json( std::string( R"({"m":{"$mat_real":[100000,100000]}})" ) ) );
    CHECK( r( "m" ).get_type() == GC_type::MAP );
    REQUIRE( r.from_yaml( std::string( "m: { $mat_real: [ 100000, 100000 ] }\n" ) ) );
    CHECK( r( "m" ).get_type() == GC_type::MAP );
  }
}

// ---------------------------------------------------------------------------
// YAML pre-scan guard
// ---------------------------------------------------------------------------
TEST_CASE( "YAML depth guard is not bypassed by a stray quote", "[regression][yaml][depth]" )
{
  GenericContainer g;
  g["keep"] = 1;
  std::size_t const N = 300'000;
  std::string const open = std::string( N, '[' ), close = std::string( N, ']' );

  SECTION( "apostrophe in a plain scalar" ) { CHECK_FALSE( g.from_yaml( "a: it's\nb: " + open + close + "\n'" ) ); }
  SECTION( "double quote in a plain scalar" ) { CHECK_FALSE( g.from_yaml( "a: say \"hi\nb: " + open + close + "\n\"" ) ); }
  SECTION( "apostrophe then braces" ) { CHECK_FALSE( g.from_yaml( "a: don't\nb: " + repeat( "{a: ", N ) + "1" + std::string( N, '}' ) + "\nc: 'x" ) ); }
  SECTION( "quote at the start of a block-scalar line" )
  {
    CHECK_FALSE( g.from_yaml( "a: |\n  \"\nb: " + open + close + "\n# \"\n" ) );
  }
  SECTION( "quote at the start of a plain continuation line" )
  {
    CHECK_FALSE( g.from_yaml( "a: foo\n  \"\nb: " + open + close + "\n# \"\n" ) );
  }
  SECTION( "closers hidden in a multi-line quoted scalar" )
  {
    CHECK_FALSE( g.from_yaml( "[\"a\n]\", " + repeat( "[\"a\n]\", ", 3000 ) + "1]\n" ) );
  }
  SECTION( "comment inside a multi-line quoted scalar" )
  {
    CHECK_FALSE( g.from_yaml( "[\"x\n # \", " + open + close + "]\n" ) );
  }
  SECTION( "plain deep flow" ) { CHECK_FALSE( g.from_yaml( open + close ) ); }
  CHECK( g( "keep" ).get_int() == 1 );
}

TEST_CASE( "YAML block nesting deeper than 512 is rejected before fkYAML overflows", "[regression][yaml][depth]" )
{
  GenericContainer g;
  SECTION( "nested mappings by indentation" )
  {
    std::string doc;
    for ( std::size_t i{ 0 }; i < 20'000; ++i ) doc += std::string( i, ' ') + "a:\n";
    doc += std::string( 20'000, ' ' ) + "x: 1\n";
    CHECK_FALSE( g.from_yaml( doc ) );
  }
  SECTION( "nested sequences by indentation" )
  {
    std::string doc;
    for ( std::size_t i{ 0 }; i < 20'000; ++i ) doc += std::string( i, ' ' ) + "-\n";
    doc += std::string( 20'000, ' ' ) + "- 1\n";
    CHECK_FALSE( g.from_yaml( doc ) );
  }
  SECTION( "- - - - ..." ) { CHECK_FALSE( g.from_yaml( repeat( "- ", 100'000 ) + "1\n" ) ); }
  SECTION( "moderate block nesting is fine" )
  {
    std::string doc;
    for ( std::size_t i{ 0 }; i < 100; ++i ) doc += std::string( 2 * i, ' ' ) + "a:\n";
    doc += std::string( 200, ' ' ) + "x: 1\n";
    CHECK( g.from_yaml( doc ) );
    CHECK( g.from_yaml( repeat( "- ", 100 ) + "1\n" ) );
  }
}

TEST_CASE( "YAML depth guard does not reject legal documents", "[regression][yaml][depth]" )
{
  GenericContainer g;
  // brackets inside a plain scalar (block context) are text
  REQUIRE( g.from_yaml( "a: x" + std::string( 600, '[' ) + "\nb: 2\n" ) );
  CHECK( g( "a" ).get_string() == "x" + std::string( 600, '[' ) );
  CHECK( g( "b" ).get_int() == 2 );
  // apostrophes and brackets in plain scalars
  REQUIRE( g.from_yaml( "a: it's " + std::string( 600, '[' ) + "\nb: don't\n" ) );
  CHECK( g( "b" ).get_string() == "don't" );
  // brackets in quoted scalars and comments
  REQUIRE( g.from_yaml( "a: \"" + std::string( 600, '[' ) + "\"\nb: '" + std::string( 600, '{' ) + "'\n# " +
                        std::string( 600, '[' ) + "\nc: 3 # " + std::string( 600, '{' ) + "\n" ) );
  CHECK( g( "a" ).get_string() == std::string( 600, '[' ) );
  CHECK( g( "c" ).get_int() == 3 );
  // genuine nesting up to the limit
  REQUIRE( g.from_yaml( std::string( 500, '[' ) + std::string( 500, ']' ) ) );
  // JSON-like flow mapping with quoted keys
  REQUIRE( g.from_yaml( "{\"a\": [1, 2], 'b': {\"c\":\"d\"}}" ) );
  CHECK( g( "b" )( "c" ).get_string() == "d" );
}

TEST_CASE( "YAML keys that collide after conversion to text are an error", "[regression][yaml]" )
{
  GenericContainer g;
  g["keep"] = 1;
  for ( char const * doc : { "{1: a, 1: b}\n", "{1: a, 1.0: b}\n", "{true: x, \"true\": y}\n", "{~: x, \"null\": y}\n", "{\"1\": a, 1: b}\n",
                             "a: 1\nb: 2\na: 3\n" } )
  {
    INFO( doc );
    GenericContainer r;
    r["keep"] = 1;
    CHECK_FALSE( r.from_yaml( std::string( doc ) ) );
    CHECK( r( "keep" ).get_int() == 1 );  // untouched on failure
  }
  GenericContainer r;
  REQUIRE( r.from_yaml( std::string( "{1: a, 2: b, x: c}\n" ) ) );
  CHECK( r( "2" ).get_string() == "b" );
}

// ---------------------------------------------------------------------------
// TOML depth
// ---------------------------------------------------------------------------
TEST_CASE( "TOML table nesting deeper than 512 is rejected", "[regression][toml][depth]" )
{
  auto header = []( std::size_t n, bool array_of_tables )
  {
    std::string h;
    for ( std::size_t i{ 0 }; i < n; ++i ) h += ( i ? ".a" : "a" );
    return std::string( array_of_tables ? "[[" : "[" ) + h + ( array_of_tables ? "]]" : "]" ) + "\nx = 1\n";
  };
  GenericContainer g;
  g["keep"] = 1;
  CHECK( g.from_toml( header( 100, false ) ) );
  CHECK( g.from_toml( header( 100, true ) ) );
  for ( std::size_t n : { std::size_t( 600 ), std::size_t( 20'000 ), std::size_t( 100'000 ) } )
  {
    INFO( n );
    GenericContainer r;
    r["keep"] = 1;
    CHECK_FALSE( r.from_toml( header( n, false ) ) );
    CHECK_FALSE( r.from_toml( header( n, true ) ) );
    CHECK( r( "keep" ).get_int() == 1 );
  }
  std::string dotted;
  for ( std::size_t i{ 0 }; i < 100'000; ++i ) dotted += "a.";
  CHECK_FALSE( g.from_toml( dotted + "a = 1\n" ) );
}

// ---------------------------------------------------------------------------
// GC_to_TOML / GC_to_YAML return value
// ---------------------------------------------------------------------------
TEST_CASE( "GC_to_TOML and GC_to_YAML report success", "[regression][toml][yaml]" )
{
  GenericContainer ok;
  ok["a"] = 1;
  GenericContainer notmap;
  notmap = 3;
  GenericContainer nulls;
  nulls["v"].set_vector( 2 );  // two NOTYPE elements: no TOML representation

  std::string s{ "junk" };
  CHECK( GC_to_TOML( ok, s ) );
  CHECK( s.find( "a = 1" ) != std::string::npos );
  CHECK_FALSE( GC_to_TOML( notmap, s ) );
  CHECK( s.empty() );
  CHECK_FALSE( GC_to_TOML( nulls, s ) );
  CHECK( s.empty() );

  std::ostringstream os;
  CHECK( GC_to_TOML( ok, os ) );
  std::ostringstream os2;
  CHECK_FALSE( GC_to_TOML( notmap, os2 ) );
  CHECK( os2.str().empty() );

  CHECK( GC_to_YAML( ok, s ) );
  CHECK( s.find( "a: 1" ) != std::string::npos );
  std::ostringstream os3;
  CHECK( GC_to_YAML( ok, os3 ) );
  bool const b = GC_to_YAML( notmap, s );  // scalar root is a valid YAML document
  CHECK( b );
}
