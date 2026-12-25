/*--------------------------------------------------------------------------*\
 |                                                                          |
 |  Copyright (C) 2025                                                      |
 |                                                                          |
 |         , __                 , __                                        |
 |        /|/  \               /|/  \                                       |
 |         | __/ _   ,_         | __/ _   ,_                                |
 |         |   \|/  /  |  |   | |   \|/  /  |  |   |                        |
 |         |(__/|__/   |_/ \_/|/|(__/|__/   |_/ \_/|/                       |
 |                           /|                   /|                        |
 |                           \|                   \|                        |
 |                                                                          |
 |      Enrico Bertolazzi                                                   |
 |      Dipartimento di Ingegneria Industriale                              |
 |      Università degli Studi di Trento                                    |
 |      email: enrico.bertolazzi@unitn.it                                   |
 |                                                                          |
\*--------------------------------------------------------------------------*/

//
// file: from_yaml.cc
//

#ifdef __clang__
#pragma clang diagnostic ignored "-Wexit-time-destructors"
#pragma clang diagnostic ignored "-Wglobal-constructors"
#pragma clang diagnostic ignored "-Wcovered-switch-default"
#pragma clang diagnostic ignored "-Wdocumentation-unknown-command"
#pragma clang diagnostic ignored "-Wdeprecated-copy-with-user-provided-dtor"
#pragma clang diagnostic ignored "-Wshadow-field-in-constructor"
#pragma clang diagnostic ignored "-Wsign-conversion"
#pragma clang diagnostic ignored "-Wshorten-64-to-32"
#endif

#include "GenericContainer/GenericContainerInterface_yaml.hh"

#include <iterator>
#include <sstream>
#include <fstream>
#include <string>
#include <complex>
#include <cstdint>
#include <regex>
#include <limits>
#include <cstdlib>
#include <cmath>
#include <charconv>
#include <vector>

// #include "yaml-cpp/yaml.h"
// fkYAML/node.hpp is vendored third-party code; it's included with a quoted
// path resolved relative to this file's own directory, which bypasses the
// SYSTEM-marked include path set up for src_yaml_interface in CMakeLists.txt
// (that only affects lookups going through the compiler's search list, not
// this same-directory quote-include resolution), so its warnings need to be
// silenced here instead.
#ifdef __clang__
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wformat-nonliteral"
#pragma clang diagnostic ignored "-Wold-style-cast"
#endif
#include "fkYAML/node.hpp"
#ifdef __clang__
#pragma clang diagnostic pop
#endif

namespace GC_namespace
{

  using std::complex;
  using std::istreambuf_iterator;
  using std::numeric_limits;
  using std::regex;
  using std::regex_match;
  using std::size_t;
  using std::smatch;
  using std::stod;
  using std::strtod;
  using std::strtoll;
  using std::strtoull;

  //! Resource limits applied by from_yaml to untrusted input.
  //! fkYAML resolves an alias lazily (it shares the anchored node), but converting
  //! the document materialises every alias occurrence as a full copy, so a few
  //! nested aliases ("billion laughs") expand exponentially: the total number of
  //! materialised nodes is therefore capped, as is the nesting depth (recursion).
  //! Exceeding either limit makes from_yaml fail cleanly (return false).
  static constexpr std::size_t yaml_max_depth = 512;
  static constexpr std::size_t yaml_max_nodes = std::size_t( 1 ) << 22;  // 4'194'304

  //! Cheap pre-scan of the raw text: true if the nesting of the document exceeds
  //! yaml_max_depth, either as flow brackets `[` `{` or as block indentation
  //! (`a:\n  a:\n    a:` ..., `- - - ...`). fkYAML itself overflows the stack (SIGSEGV)
  //! on ~10^4..10^5 nested levels, before any check on the node tree can run, so the
  //! limit must also be enforced on the text. This is not a YAML parser: it is written
  //! so that every approximation can only OVER-estimate the depth (a document whose real
  //! depth is above the limit is never accepted); the price is that a few exotic
  //! documents (hundreds of unbalanced `[` at the start of literal block-scalar lines)
  //! are rejected.
  //!  - Block depth: number of distinct nested indentation columns (plus the `- `/`? `
  //!    indicators of one line), counted on every line, ignoring quotes.
  //!  - Flow depth: `[`/`{` count only where a token can start (line start, after `: `,
  //!    `- `, `? `, `,` and inside flow brackets); in block context a `[` in the middle of a
  //!    plain scalar (`a: x[[[`) is text. A quote opens a quoted scalar only at a token start
  //!    (`a: it's` is a plain scalar) and only a quoted scalar closed on the same line is
  //!    skipped; a quote left open at the end of the line switches to a mode that counts
  //!    openers, never closers, and ignores comments, until the quote is closed.
  static bool yaml_text_too_deep( string const & text )
  {
    std::size_t const n{ text.size() };
    auto const        is_blank{ []( char const ch ) { return ch == ' ' || ch == '\t'; } };
    auto const        ends_token{ [&]( std::size_t const k ) { return k >= n || is_blank( text[k] ) || text[k] == '\n' || text[k] == '\r'; } };

    // ---- block depth, from the indentation (quote blind) ----
    {
      std::vector<std::size_t> cols;
      std::size_t              i{ 0 };
      while ( i < n )
      {
        std::size_t eol{ text.find( '\n', i ) };
        if ( eol == string::npos ) eol = n;
        std::size_t p{ i };
        while ( p < eol && text[p] == ' ' ) ++p;
        if ( p < eol && text[p] != '#' && text[p] != '\r' )
        {
          std::size_t col{ p - i };
          while ( !cols.empty() && cols.back() > col ) cols.pop_back();
          if ( cols.empty() || col > cols.back() ) cols.push_back( col );
          while ( p < eol && ( text[p] == '-' || text[p] == '?' ) && ends_token( p + 1 ) )
          {
            ++p;
            while ( p < eol && is_blank( text[p] ) ) ++p;
            if ( p >= eol || text[p] == '#' || text[p] == '\r' ) break;
            col = p - i;
            if ( col > cols.back() ) cols.push_back( col );
          }
          if ( cols.size() > yaml_max_depth ) return true;
        }
        i = eol + 1;
      }
    }

    // ---- flow depth ----
    std::size_t depth{ 0 };
    bool        tok{ true };  // a token (scalar, collection, quoted scalar) can start here
    bool        adj{ false }; // previous token was a quoted scalar or a flow collection (JSON-like `"k":v`)
    char        mlq{ 0 };     // quote of an unterminated (multi-line) quoted scalar
    for ( std::size_t i{ 0 }; i < n; ++i )
    {
      char const c{ text[i] };
      if ( mlq != 0 )
      {
        if ( mlq == '"' && c == '\\' ) ++i;
        else if ( c == mlq )
        {
          if ( mlq == '\'' && i + 1 < n && text[i + 1] == '\'' ) ++i;
          else { mlq = 0; tok = false; adj = true; }
        }
        else if ( ( c == '[' || c == '{' ) && ++depth > yaml_max_depth ) return true;
        continue;
      }
      switch ( c )
      {
        case '\n':
          if ( depth == 0 ) { tok = true; adj = false; }
          break;
        case ' ':
        case '\t':
        case '\r': break;
        case '#':
          if ( i == 0 || is_blank( text[i - 1] ) || text[i - 1] == '\n' || text[i - 1] == '\r' )
          {
            while ( i + 1 < n && text[i + 1] != '\n' ) ++i;
          }
          else { tok = false; adj = false; }
          break;
        case '"':
        case '\'':
          if ( tok )
          {
            std::size_t j{ i + 1 };
            bool        closed{ false };
            while ( j < n && text[j] != '\n' )
            {
              if ( c == '"' && text[j] == '\\' ) { j += 2; continue; }
              if ( text[j] == c )
              {
                if ( c == '\'' && j + 1 < n && text[j + 1] == '\'' ) { j += 2; continue; }
                closed = true;
                break;
              }
              ++j;
            }
            if ( closed ) { i = j; adj = true; }
            else { mlq = c; adj = false; }
          }
          else { adj = false; }
          tok = false;
          break;
        case '[':
        case '{':
          if ( depth > 0 || tok )
          {
            if ( ++depth > yaml_max_depth ) return true;
            tok = true;
          }
          else { tok = false; }
          adj = false;
          break;
        case ']':
        case '}':
          if ( depth > 0 ) { --depth; adj = true; }
          else adj = false;
          tok = false;
          break;
        case ',':
          tok = depth > 0;
          adj = false;
          break;
        case ':':
          if ( ends_token( i + 1 ) || ( depth > 0 && ( adj || text[i + 1] == ',' || text[i + 1] == '[' || text[i + 1] == ']' ||
                                                      text[i + 1] == '{' || text[i + 1] == '}' ) ) )
            tok = true;
          else tok = false;
          adj = false;
          break;
        case '-':
        case '?':
          if ( !( tok && ends_token( i + 1 ) ) ) tok = false;  // else: block indicator, a token can follow
          adj = false;
          break;
        case '&':
        case '!':
          if ( tok )  // anchor / tag: properties of the token that follows
          {
            while ( i + 1 < n && !ends_token( i + 1 ) && ( depth == 0 || ( text[i + 1] != ',' && text[i + 1] != ']' && text[i + 1] != '}' ) ) )
              ++i;
          }
          else tok = false;
          adj = false;
          break;
        default:
          tok = false;
          adj = false;
          break;
      }
    }
    return false;
  }

  //! Text of a scalar mapping key (GenericContainer map keys are strings).
  //! Returns false for non scalar keys (sequence / mapping).
  static bool yaml_key_text( fkyaml::node const & key, string & text )
  {
    switch ( key.get_type() )
    {
      case fkyaml::node_type::STRING: text = key.get_value<string>(); return true;
      case fkyaml::node_type::BOOLEAN: text = key.get_value<bool>() ? "true" : "false"; return true;
      case fkyaml::node_type::INTEGER: text = std::to_string( key.get_value<std::int64_t>() ); return true;
      case fkyaml::node_type::NULL_OBJECT: text = "null"; return true;
      case fkyaml::node_type::FLOAT:
      {
        double const x{ key.get_value<double>() };
        if ( std::isnan( x ) ) { text = ".nan"; return true; }
        if ( std::isinf( x ) ) { text = x < 0 ? "-.inf" : ".inf"; return true; }
        char       buf[64];
        auto const res{ std::to_chars( buf, buf + sizeof( buf ), x ) };
        text.assign( buf, res.ptr );
        return true;
      }
      default: return false;
    }
  }

  //! Decoder of `{ $mat_integer|$mat_long|$mat_real|$mat_complex: [ nrows, ncols ] }` with
  //! nrows * ncols == 0. Returns false (gc untouched) for anything else.
  static bool yaml_empty_matrix( fkyaml::node const & node, GenericContainer & gc )
  {
    for ( auto const it : node.map_items() )
    {
      if ( !it.key().is_string() ) return false;
      string const tag{ it.key().get_value<string>() };
      if ( tag != "$mat_integer" && tag != "$mat_long" && tag != "$mat_real" && tag != "$mat_complex" ) return false;
      fkyaml::node const & d{ it.value() };
      if ( !d.is_sequence() || d.size() != 2 || !d[0].is_integer() || !d[1].is_integer() ) return false;
      std::int64_t const nr{ d[0].get_value<std::int64_t>() };
      std::int64_t const nc{ d[1].get_value<std::int64_t>() };
      constexpr std::int64_t dim_max{ std::numeric_limits<std::uint32_t>::max() };
      if ( nr < 0 || nc < 0 || nr > dim_max || nc > dim_max || ( nr != 0 && nc != 0 ) ) return false;
      auto const r{ static_cast<std::size_t>( nr ) };
      auto const c{ static_cast<std::size_t>( nc ) };
      if ( tag == "$mat_integer" ) gc.set_mat_int( r, c );
      else if ( tag == "$mat_long" ) gc.set_mat_long( r, c );
      else if ( tag == "$mat_real" ) gc.set_mat_real( r, c );
      else gc.set_mat_complex( r, c );
      return true;
    }
    return false;
  }

  static bool YAML_to_GC( fkyaml::node const & node, GenericContainer & gc, std::size_t const depth, std::size_t & nodes )
  {
    if ( depth > yaml_max_depth || ++nodes > yaml_max_nodes )
    {
      std::cerr << "GenericContainer::from_yaml: document too deeply nested or too large (aliases expanded)\n";
      return false;
    }
    bool ok{ true };
    switch ( node.get_type() )
    {
      case fkyaml::node_type::NULL_OBJECT:
      {
        gc.clear();
        break;
      }
      case fkyaml::node_type::BOOLEAN:
      {
        gc.set_bool( node.get_value<bool>() );
        break;
      }
      case fkyaml::node_type::INTEGER:
      {
        std::int64_t tmp{ node.get_value<std::int64_t>() };
        if ( tmp >= numeric_limits<int32_t>::min() && tmp <= numeric_limits<int32_t>::max() )
        {
          gc.set_int( std::int32_t( tmp ) );
        }
        else
        {
          gc.set_long( tmp );
        }
        break;
      }
      case fkyaml::node_type::FLOAT:
      {
        gc = node.get_value<double>();
        break;
      }
      case fkyaml::node_type::STRING:
      {
        gc.set_string( node.get_value<string>() );
        break;
      }
      case fkyaml::node_type::SEQUENCE:
      {
        size_t        N{ node.size() };
        vector_type & V{ gc.set_vector( static_cast<unsigned>( N ) ) };
        for ( size_t i{ 0 }; ok && i < N; ++i ) ok = YAML_to_GC( node[i], V[i], depth + 1, nodes );
        break;
      }
      case fkyaml::node_type::MAPPING:
      {
        // `{ $complex: [ re, im ] }` is the representation written by to_yaml for complex numbers
        if ( node.size() == 1 && node.contains( "$complex" ) )
        {
          fkyaml::node const & c{ node["$complex"] };
          if ( c.is_sequence() && c.size() == 2 )
          {
            double part[2];
            bool   numeric{ true };
            for ( size_t k{ 0 }; k < 2; ++k )
            {
              if ( c[k].is_float_number() ) part[k] = c[k].get_value<double>();
              else if ( c[k].is_integer() ) part[k] = static_cast<double>( c[k].get_value<std::int64_t>() );
              else numeric = false;
            }
            if ( numeric )
            {
              gc.set_complex( part[0], part[1] );
              break;
            }
          }
        }
        // `{ $mat_<type>: [ nrows, ncols ] }` is the representation written by to_yaml for a matrix
        // without entries (0 rows or 0 columns), which a sequence of columns cannot represent
        if ( node.size() == 1 && yaml_empty_matrix( node, gc ) ) break;
        map_type & M{ gc.set_map() };
        for ( auto const it : node.map_items() )
        {
          string key;
          ok = yaml_key_text( it.key(), key );
          if ( !ok )
          {
            std::cerr << "GenericContainer::from_yaml: mapping key is not a scalar\n";
            break;
          }
          // keys of different YAML types can collapse to the same text ({1: a, 1.0: b} is not
          // a duplicate for YAML, but it is for a string keyed map): never overwrite silently
          auto [pos, inserted] = M.try_emplace( key );
          if ( !inserted )
          {
            std::cerr << "GenericContainer::from_yaml: duplicate mapping key \"" << key << "\"\n";
            ok = false;
            break;
          }
          ok = YAML_to_GC( it.value(), pos->second, depth + 1, nodes );
          if ( !ok ) break;
        }
        break;
      }
    }
    return ok;
  }

  bool GenericContainer::from_yaml( istream_type & stream )
  {
    bool ok{ true };
    try
    {
      // deserialize the loaded file contents.
      // The document replaces the content (like from_json): it is converted into
      // a local container, moved into *this only on success, so on failure *this
      // is left untouched.
      string const text{ istreambuf_iterator<char>( stream ), istreambuf_iterator<char>() };
      if ( yaml_text_too_deep( text ) )
      {
        std::cerr << "GenericContainer::from_yaml: document too deeply nested\n";
        return false;
      }
      fkyaml::node     root = fkyaml::node::deserialize( text );
      GenericContainer tmp;
      std::size_t      nodes{ 0 };
      ok = YAML_to_GC( root, tmp, 0, nodes );
      if ( ok )
      {
        tmp.collapse();
        *this = std::move( tmp );
      }
    }
    catch ( std::exception const & e )
    {
      std::cerr << "GenericContainer::from_yaml: " << e.what() << '\n';
      ok = false;
    }
    catch ( ... )
    {
      std::cerr << "GenericContainer::from_yaml: failed\n";
      ok = false;
    }
    return ok;
  }

}  // namespace GC_namespace

//
// eof: from_yaml.cc
//
