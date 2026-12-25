/*--------------------------------------------------------------------------*\
 |  Regression tests: text-format bridges (YAML, TOML) and tables, third    |
 |  review round.                                                           |
 |  YAML: depth pre-scan bypasses, multi-line quotes, UTF-8 validation,     |
 |  scalar byte budget (aliases), invalid UTF-8 on output, multi documents, |
 |  locale independent matrix dimensions; round trip notes (LONG, tags).    |
 |  Tables: out of range reals, blanks around tokens, header validation,    |
 |  strong guarantee of read_formatted_data / read_formatted_data2.         |
 |  The deep-nesting cases only check that the guards trigger: they must    |
 |  never crash the test binary.                                            |
\*--------------------------------------------------------------------------*/

#include "gc_test_utils.hh"

#include "GenericContainer/GenericContainerInterface_toml.hh"
#include "GenericContainer/GenericContainerInterface_yaml.hh"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <limits>
#include <locale>
#include <sstream>
#include <stdexcept>
#include <string>

using namespace GC_namespace;

namespace
{
  std::string repeat( std::string const & s, std::size_t n )
  {
    std::string r;
    r.reserve( s.size() * n );
    for ( std::size_t i{ 0 }; i < n; ++i ) r += s;
    return r;
  }

  // a container with a marker, to check that a failed read leaves it untouched
  GenericContainer marked()
  {
    GenericContainer g;
    g["keep"] = 1;
    return g;
  }

  bool untouched( GenericContainer const & g ) { return g.exists( "keep" ) && g( "keep" ).get_int() == 1; }

  struct grouping_numpunct : std::numpunct<char>
  {
    char        do_thousands_sep() const override { return '.'; }
    std::string do_grouping() const override { return "\1"; }
  };
}  // namespace

// ---------------------------------------------------------------------------
// YAML depth pre-scan
// ---------------------------------------------------------------------------
TEST_CASE( "YAML pre-scan: blank/tab-only lines do not reset the indentation", "[text3][yaml][depth]" )
{
  // `a:` nested 20000 levels, a "\t\n" line after every one (used to empty the stack)
  std::string doc;
  for ( std::size_t k{ 0 }; k < 1500; ++k )
  {
    doc += std::string( k, ' ' ) + "a:\n";
    doc += "\t\n";
    doc += "  # comment\n";
  }
  doc += std::string( 1500, ' ' ) + "x: 1\n";
  GenericContainer g = marked();
  CHECK_FALSE( g.from_yaml( doc ) );
  CHECK( untouched( g ) );
}

TEST_CASE( "YAML pre-scan: flow openers after a document marker are counted", "[text3][yaml][depth]" )
{
  GenericContainer g = marked();
  CHECK_FALSE( g.from_yaml( "--- " + std::string( 100000, '[' ) + std::string( 100000, ']' ) + "\n" ) );
  CHECK( untouched( g ) );
  CHECK_FALSE( g.from_yaml( "--- !!seq " + std::string( 100000, '[' ) + "\n" ) );
  CHECK_FALSE( g.from_yaml( "--- &x " + std::string( 100000, '{' ) + "\n" ) );
  CHECK( untouched( g ) );
  // the same marker with a shallow flow sequence is fine
  GenericContainer ok;
  REQUIRE( ok.from_yaml( "--- [ [ 1, 2 ], [ 3, 4 ] ]\n" ) );
  CHECK( ok.get_type() != GC_type::NOTYPE );
}

TEST_CASE( "YAML pre-scan: anchors and tags stop at flow indicators", "[text3][yaml][depth]" )
{
  GenericContainer g = marked();
  CHECK_FALSE( g.from_yaml( "- &x" + std::string( 100000, '[' ) + "\n" ) );
  CHECK_FALSE( g.from_yaml( "a: !t" + std::string( 100000, '{' ) + "\n" ) );
  CHECK_FALSE( g.from_yaml( "[ &x" + std::string( 100000, '[' ) + "\n" ) );
  CHECK( untouched( g ) );
}

TEST_CASE( "YAML pre-scan: brackets in a closed multi-line quote are text", "[text3][yaml][depth]" )
{
  GenericContainer g;
  std::string const doc = "k: \"" + repeat( "{}", 600 ) + "\n  end\"\nz: 1\n";
  REQUIRE( g.from_yaml( doc ) );
  CHECK( g( "z" ).get_int() == 1 );
  CHECK( g( "k" ).get_string().size() > 1200 );

  // inside a flow sequence, too
  GenericContainer g2;
  std::string const doc2 = "k: [ \"" + repeat( "{}", 600 ) + "\n  end\", 1 ]\n";
  REQUIRE( g2.from_yaml( doc2 ) );
  CHECK( g2( "k" ).get_num_elements() == 2 );

  // an unterminated quote with a very deep real nesting is still rejected
  GenericContainer g3 = marked();
  CHECK_FALSE( g3.from_yaml( "k: \"\n" + std::string( 100000, '[' ) ) );
  CHECK( untouched( g3 ) );
}

TEST_CASE( "YAML pre-scan: compact sequences and block + flow are a combined estimate", "[text3][yaml][depth]" )
{
  // `- a:` nesting: two levels (sequence + mapping) per line
  auto const compact = []( std::size_t const levels )
  {
    std::string d;
    for ( std::size_t k{ 0 }; k < levels; ++k ) d += std::string( 2 * k, ' ' ) + "- a:\n";
    d += std::string( 2 * levels, ' ' ) + "- 1\n";
    return d;
  };
  GenericContainer g = marked();
  SECTION( "compact" )
  {
    CHECK( g.from_yaml( compact( 50 ) ) );
  }
  SECTION( "compact deep" )
  {
    CHECK_FALSE( g.from_yaml( compact( 1500 ) ) );
    CHECK( untouched( g ) );
  }
  SECTION( "sequence written at the same column as its key" )
  {
    std::string same;
    for ( std::size_t k{ 0 }; k < 1500; ++k ) same += std::string( k, ' ' ) + "a:\n" + std::string( k, ' ' ) + "- b:\n";
    CHECK_FALSE( g.from_yaml( same ) );
    CHECK( untouched( g ) );
  }
  SECTION( "block depth and flow depth add up: 300 + 300 > 512, each alone is accepted" )
  {
    std::string block;
    for ( std::size_t k{ 0 }; k < 300; ++k ) block += std::string( k, ' ' ) + "a:\n";
    std::string const flow = std::string( 300, '[' ) + std::string( 300, ']' );
    GenericContainer  only_block, only_flow;
    CHECK( only_block.from_yaml( block + std::string( 300, ' ' ) + "x: 1\n" ) );
    CHECK( only_flow.from_yaml( flow + "\n" ) );
    CHECK_FALSE( g.from_yaml( block + std::string( 300, ' ' ) + "x: " + flow + "\n" ) );
    CHECK( untouched( g ) );
  }
  SECTION( "long flat lists are not penalised" )
  {
    GenericContainer flat;
    CHECK( flat.from_yaml( repeat( "- b: 1\n", 5000 ) ) );
    CHECK( flat.get_num_elements() == 5000 );
    GenericContainer flat2;
    CHECK( flat2.from_yaml( "a:\n" + repeat( "- b: 1\n", 5000 ) ) );
    GenericContainer flat3;
    CHECK( flat3.from_yaml( repeat( "- b:\n    c: 1\n", 3000 ) ) );
  }
  SECTION( "items with a null value are nested by fkYAML: no stack overflow" )
  {
    CHECK_FALSE( g.from_yaml( "a:\n" + repeat( "- b:\n", 20000 ) ) );
    CHECK_FALSE( g.from_yaml( repeat( "- b:\n", 20000 ) ) );
    CHECK( untouched( g ) );
  }
}

// ---------------------------------------------------------------------------
// YAML: UTF-8 validation, single document
// ---------------------------------------------------------------------------
TEST_CASE( "from_yaml rejects invalid UTF-8 and NUL bytes", "[text3][yaml][utf8]" )
{
  GenericContainer g = marked();
  CHECK_FALSE( g.from_yaml( std::string( "a: \xE2\x82" ) ) );      // truncated 3-byte sequence at the end
  CHECK_FALSE( g.from_yaml( std::string( "a: \xF0\x9F\x98" ) ) );  // truncated 4-byte sequence at the end
  CHECK_FALSE( g.from_yaml( std::string( "a: \xC3" ) ) );
  CHECK_FALSE( g.from_yaml( std::string( "a: \xC3( b\n" ) ) );     // lead byte, no continuation
  CHECK_FALSE( g.from_yaml( std::string( "a: \xC0\x80\n" ) ) );    // overlong
  CHECK_FALSE( g.from_yaml( std::string( "a: \xED\xA0\x80\n" ) ) );  // surrogate
  CHECK_FALSE( g.from_yaml( std::string( "a: \xF4\x90\x80\x80\n" ) ) );  // > U+10FFFF
  CHECK_FALSE( g.from_yaml( std::string( "a: \x80\n" ) ) );        // stray continuation byte
  CHECK_FALSE( g.from_yaml( std::string( "a: \xFF\n" ) ) );
  CHECK_FALSE( g.from_yaml( std::string( "a\0: 1\n", 6 ) ) );
  CHECK_FALSE( g.from_yaml( std::string( "a\0", 2 ) ) );             // would select the UTF-16LE reader of fkYAML
  CHECK_FALSE( g.from_yaml( std::string( "\xFF\xFE" "a\0", 4 ) ) );  // UTF-16LE BOM
  CHECK_FALSE( g.from_yaml( std::string( "\xFE\xFF\0a\0", 5 ) ) );   // UTF-16BE BOM, odd length
  CHECK( untouched( g ) );

  GenericContainer ok;
  REQUIRE( ok.from_yaml( "a: \"\xC3\xA9\xE2\x82\xAC\xF0\x9F\x98\x80\"\n" ) );
  CHECK( ok( "a" ).get_string() == "\xC3\xA9\xE2\x82\xAC\xF0\x9F\x98\x80" );
  GenericContainer bom;
  REQUIRE( bom.from_yaml( "\xEF\xBB\xBF" "a: 1\n" ) );
  CHECK( bom( "a" ).get_int() == 1 );
}

TEST_CASE( "from_yaml accepts a single document only", "[text3][yaml][docs]" )
{
  GenericContainer g = marked();
  CHECK_FALSE( g.from_yaml( "a: 1\n---\nb: 2\n" ) );
  CHECK( untouched( g ) );
  CHECK_FALSE( g.from_yaml( "---\na: 1\n---\nb: 2\n" ) );
  CHECK_FALSE( g.from_yaml( "a: 1\n...\n---\nb: 2\n" ) );
  CHECK( untouched( g ) );

  GenericContainer one;
  REQUIRE( one.from_yaml( "---\na: 1\n" ) );
  CHECK( one( "a" ).get_int() == 1 );
  GenericContainer two;
  REQUIRE( two.from_yaml( "a: 1\n" ) );
  CHECK( two( "a" ).get_int() == 1 );
  GenericContainer three;
  REQUIRE( three.from_yaml( "--- [ 1, 2 ]\n" ) );
  CHECK( three.get_num_elements() == 2 );
}

// ---------------------------------------------------------------------------
// YAML: alias expansion budget
// ---------------------------------------------------------------------------
TEST_CASE( "from_yaml caps the scalar bytes materialised by aliases", "[text3][yaml][aliases]" )
{
  // a 1 MiB scalar aliased 300 times: 300 MiB once expanded, the document is ~1 MiB
  std::string const big = std::string( 1u << 20, 'x' );
  std::string const doc = "a: &x " + big + "\nb: [ " + repeat( "*x, ", 299 ) + "*x ]\n";
  GenericContainer  g   = marked();
  CHECK_FALSE( g.from_yaml( doc ) );
  CHECK( untouched( g ) );

  // below the cap it is accepted
  std::string const doc2 = "a: &x " + big + "\nb: [ " + repeat( "*x, ", 7 ) + "*x ]\n";
  GenericContainer  g2;
  REQUIRE( g2.from_yaml( doc2 ) );
  CHECK( g2( "b" ).get_num_elements() == 8 );

  // aliased long keys are charged too
  std::string const doc3 = "a: &x " + big + "\nb: [ " + repeat( "{ *x : 1 }, ", 299 ) + "{ *x : 1 } ]\n";
  GenericContainer  g3   = marked();
  CHECK_FALSE( g3.from_yaml( doc3 ) );
  CHECK( untouched( g3 ) );
}

// ---------------------------------------------------------------------------
// YAML output
// ---------------------------------------------------------------------------
TEST_CASE( "to_yaml replaces invalid UTF-8 with U+FFFD", "[text3][yaml][utf8]" )
{
  GenericContainer g;
  g["k\xFF"]     = std::string( "a\xFF" "b\xC3" );  // lone 0xFF, truncated sequence
  g["list"]      = vec_string_type{ "\xED\xA0\x80", "ok\xC3\xA9" };
  g["valid"]     = std::string( "\xC3\xA9\xE2\x82\xAC\xF0\x9F\x98\x80" );
  g["ctrl\x01"]  = std::string( "\xE2\x82" "x" );  // truncated, followed by ASCII
  std::string const text = g.to_yaml();
  INFO( text );
  GenericContainer r;
  REQUIRE( r.from_yaml( text ) );
  std::string const fffd = "\xEF\xBF\xBD";
  CHECK( r( "k" + fffd ).get_string() == "a" + fffd + "b" + fffd );
  CHECK( r( "valid" ).get_string() == "\xC3\xA9\xE2\x82\xAC\xF0\x9F\x98\x80" );
  vec_string_type const & v = r( "list" ).get_vec_string();
  REQUIRE( v.size() == 2 );
  CHECK( v[0] == fffd + fffd + fffd );
  CHECK( v[1] == "ok\xC3\xA9" );
  CHECK( r( "ctrl\x01" ).get_string() == fffd + "x" );
}

TEST_CASE( "to_yaml writes matrix dimensions without the stream flags or locale", "[text3][yaml]" )
{
  GenericContainer g;
  g.set_mat_real( 0, 1234567 );
  std::ostringstream ss;
  ss.imbue( std::locale( std::locale::classic(), new grouping_numpunct ) );
  ss << std::hex << std::showbase << std::uppercase;
  g.to_yaml( ss );
  CHECK( ss.str() == "{ $mat_real: [ 0, 1234567 ] }\n" );
  GenericContainer r;
  REQUIRE( r.from_yaml( ss.str() ) );
  CHECK( r.get_type() == GC_type::MAT_REAL );
  CHECK( r.get_mat_real().num_cols() == 1234567 );
}

// ---------------------------------------------------------------------------
// Round trip notes (documented behaviour)
// ---------------------------------------------------------------------------
TEST_CASE( "YAML/TOML: LONG values that fit in 32 bits come back as INTEGER types", "[text3][yaml][toml]" )
{
  GenericContainer g;
  g["l"]  = long_type( 7 );
  g["vl"] = vec_long_type{ 1, 2, 3 };
  g["big"] = long_type( 5'000'000'000LL );
  GenericContainer y, t;
  REQUIRE( y.from_yaml( g.to_yaml() ) );
  REQUIRE( t.from_toml( g.to_toml() ) );
  for ( GenericContainer * r : { &y, &t } )
  {
    CHECK( ( *r )( "l" ).get_type() == GC_type::INTEGER );
    CHECK( ( *r )( "vl" ).get_type() == GC_type::VEC_INTEGER );
    CHECK( ( *r )( "big" ).get_type() == GC_type::LONG );
    CHECK( ( *r )( "l" ).get_int() == 7 );
  }
}

TEST_CASE( "YAML/TOML: single-key tag maps decode as tagged values", "[text3][yaml][toml]" )
{
  GenericContainer y;
  REQUIRE( y.from_yaml( "{ $complex: [ 1.5, -2.0 ] }\n" ) );
  CHECK( y.get_type() == GC_type::COMPLEX );
  GenericContainer y2;
  REQUIRE( y2.from_yaml( "m: { $mat_real: [ 0, 3 ] }\n" ) );
  CHECK( y2( "m" ).get_type() == GC_type::MAT_REAL );
  GenericContainer y3;
  REQUIRE( y3.from_yaml( "{ $complex: [ 1, 2 ], other: 1 }\n" ) );  // two keys: an ordinary map
  CHECK( y3.get_type() == GC_type::MAP );

  GenericContainer t;
  REQUIRE( t.from_toml( "\"$complex\" = [ 1.5, -2.0 ]\n" ) );  // at the root
  CHECK( t.get_type() == GC_type::COMPLEX );
  GenericContainer t2;
  REQUIRE( t2.from_toml( "[c]\n\"$complex\" = [ 1.5, -2.0 ]\n" ) );
  CHECK( t2( "c" ).get_type() == GC_type::COMPLEX );
}

// ---------------------------------------------------------------------------
// Tables
// ---------------------------------------------------------------------------
TEST_CASE( "read_formatted_data: out of range reals are +-inf / 0 / subnormal", "[text3][tables]" )
{
  constexpr double inf = std::numeric_limits<double>::infinity();
  std::istringstream in( "x\n1e400\n-1e400\n1e-400\n-1e-400\n4.9406564584124654e-324\n+1e999\n2.5e-310\n1.7976931348623157e308\n" );
  GenericContainer g;
  REQUIRE_NOTHROW( g.read_formatted_data( in ) );
  vec_real_type const & v = g( "data" ).get_vector()[0].get_vec_real();
  REQUIRE( v.size() == 8 );
  CHECK( v[0] == inf );
  CHECK( v[1] == -inf );
  CHECK( v[2] == 0.0 );
  CHECK( !std::signbit( v[2] ) );
  CHECK( v[3] == 0.0 );
  CHECK( std::signbit( v[3] ) );
  CHECK( v[4] == std::numeric_limits<double>::denorm_min() );
  CHECK( v[5] == inf );
  CHECK( v[6] == 2.5e-310 );
  CHECK( v[7] == std::numeric_limits<double>::max() );
  // garbage is still an error
  std::istringstream bad( "x\n1e\n" );
  CHECK_THROWS_AS( g.read_formatted_data( bad ), std::runtime_error );
}

TEST_CASE( "read_formatted_data: blanks around the tokens are ignored", "[text3][tables]" )
{
  std::istringstream in( "a, b ,c\n1, 2 ,3\n 4,\t5,6 \n" );
  GenericContainer   g;
  REQUIRE_NOTHROW( g.read_formatted_data( in, "#%", "," ) );
  CHECK( g( "headers" ).get_vec_string() == vec_string_type{ "a", "b", "c" } );
  vector_type const & d = g( "data" ).get_vector();
  REQUIRE( d.size() == 3 );
  CHECK( d[0].get_vec_real() == vec_real_type{ 1, 4 } );
  CHECK( d[1].get_vec_real() == vec_real_type{ 2, 5 } );
  CHECK( d[2].get_vec_real() == vec_real_type{ 3, 6 } );

  std::istringstream in2( "a, b\n1, 2\n" );
  GenericContainer   g2;
  REQUIRE_NOTHROW( g2.read_formatted_data2( in2, "#%", "," ) );
  CHECK( g2( "data" )( "b" ).get_vec_real() == vec_real_type{ 2 } );
}

TEST_CASE( "write_table rejects headers that the reader would misread", "[text3][tables]" )
{
  vector_type columns( 1 );
  columns[0] = vec_real_type{ 1, 2 };
  mat_real_type mat( 2, 1 );
  mat( 0, 0 ) = 1;
  mat( 1, 0 ) = 2;

  for ( std::string const & h : { std::string(), std::string( "a\nb" ), std::string( "a\r" ),
                                  std::string( "#x" ), std::string( "a#b" ), std::string( "%x" ), std::string( "a,b" ) } )
  {
    INFO( "header: " << h );
    std::ostringstream s1, s2;
    CHECK_THROWS_AS( write_table( vec_string_type{ h }, columns, s1, ',' ), std::runtime_error );
    CHECK_THROWS_AS( write_table( vec_string_type{ h }, mat, s2, ',' ), std::runtime_error );
    CHECK( s1.str().empty() );  // rejected before anything is written
    CHECK( s2.str().empty() );
  }
  // a blank is rejected only when the delimiter is itself blank
  for ( char const delim : { ' ', '\t' } )
  {
    INFO( "delimiter: " << static_cast<int>( delim ) );
    for ( std::string const & h : { std::string( "a b" ), std::string( "a\tb" ) } )
    {
      INFO( "header: " << h );
      std::ostringstream s1, s2;
      CHECK_THROWS_AS( write_table( vec_string_type{ h }, columns, s1, delim ), std::runtime_error );
      CHECK_THROWS_AS( write_table( vec_string_type{ h }, mat, s2, delim ), std::runtime_error );
      CHECK( s1.str().empty() );
      CHECK( s2.str().empty() );
    }
  }
  // with a non blank delimiter a blank inside a header is kept and read back
  for ( std::string const & h : { std::string( "time [s]" ), std::string( "a\tb" ) } )
  {
    INFO( "header: " << h );
    std::ostringstream s0;
    REQUIRE_NOTHROW( write_table( vec_string_type{ h }, columns, s0, ',' ) );
    std::istringstream in0( s0.str() );
    GenericContainer   g0;
    REQUIRE_NOTHROW( g0.read_formatted_data( in0, "#%", "," ) );
    CHECK( g0( "headers" ).get_vec_string() == vec_string_type{ h } );
  }
  // the delimiter matters: a comma is fine with a tab delimiter
  std::ostringstream s3;
  CHECK_NOTHROW( write_table( vec_string_type{ "a,b" }, columns, s3, '\t' ) );
  // `%` inside a word is not a comment
  std::ostringstream s4;
  REQUIRE_NOTHROW( write_table( vec_string_type{ "eff%" }, columns, s4, '\t' ) );
  std::istringstream in( s4.str() );
  GenericContainer   g;
  REQUIRE_NOTHROW( g.read_formatted_data( in ) );
  CHECK( g( "headers" ).get_vec_string() == vec_string_type{ "eff%" } );
}

TEST_CASE( "read_formatted_data: a failed read leaves the container untouched", "[text3][tables]" )
{
  GenericContainer g = marked();
  std::istringstream bad( "a b\n1 2\n3 x\n" );
  CHECK_THROWS_AS( g.read_formatted_data( bad ), std::runtime_error );
  CHECK( untouched( g ) );
  CHECK( !g.exists( "headers" ) );
  std::istringstream bad2( "a b\n1 2\n3\n" );  // wrong number of columns
  CHECK_THROWS_AS( g.read_formatted_data( bad2 ), std::runtime_error );
  CHECK( untouched( g ) );

  std::istringstream good( "a b\n1 2\n" );
  REQUIRE_NOTHROW( g.read_formatted_data( good ) );
  CHECK( !g.exists( "keep" ) );  // success replaces the content
  CHECK( g.exists( "headers" ) );
}

TEST_CASE( "read_formatted_data2: a failed read leaves the container and the parameters untouched", "[text3][tables]" )
{
  GenericContainer g = marked();
  GenericContainer pars;
  pars["old"] = 5;

  std::istringstream bad( "#! alpha = 2.5\na b\n1 2\n3 x\n#! beta = 7\n" );
  CHECK_THROWS_AS( g.read_formatted_data2( bad, "#%", " \t", &pars ), std::runtime_error );
  CHECK( untouched( g ) );
  CHECK( pars.get_map().size() == 1 );
  CHECK( pars( "old" ).get_int() == 5 );

  std::istringstream dup( "#! alpha = 2.5\na a\n1 2\n" );  // duplicate header
  CHECK_THROWS_AS( g.read_formatted_data2( dup, "#%", " \t", &pars ), std::runtime_error );
  CHECK( untouched( g ) );
  CHECK( pars.get_map().size() == 1 );

  std::istringstream good( "#! alpha = 2.5\n#! name = text\na b\n1 2\n#! beta = 7\n3 4\n" );
  REQUIRE_NOTHROW( g.read_formatted_data2( good, "#%", " \t", &pars ) );
  CHECK( !g.exists( "keep" ) );
  CHECK( g( "data" )( "a" ).get_vec_real() == vec_real_type{ 1, 3 } );
  CHECK( pars( "old" ).get_int() == 5 );  // existing entries are preserved
  CHECK( pars( "alpha" ).get_real() == 2.5 );
  CHECK( pars( "beta" ).get_real() == 7.0 );
  CHECK( pars( "name" ).get_string() == "text" );

  // without parameters container the comments are simply skipped
  std::istringstream nopars( "#! alpha = 2.5\na b\n1 2\n" );
  GenericContainer   g2;
  REQUIRE_NOTHROW( g2.read_formatted_data2( nopars ) );
  CHECK( g2( "data" )( "b" ).get_vec_real() == vec_real_type{ 2 } );
}
