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

  //! Cheap pre-scan of the raw text: true if the nesting of flow brackets `[` `{` exceeds
  //! yaml_max_depth. fkYAML itself overflows the stack (SIGSEGV) on ~10^5 nested
  //! brackets, before any check on the node tree can run, so the limit must also be
  //! enforced on the text. Quoted scalars and comments are skipped; the scan can only
  //! under-estimate the depth (never reject a document whose real depth is within the limit).
  static bool yaml_text_too_deep( string const & text )
  {
    std::size_t depth{ 0 };
    std::size_t const n{ text.size() };
    for ( std::size_t i{ 0 }; i < n; ++i )
    {
      char const c{ text[i] };
      if ( c == '[' || c == '{' )
      {
        if ( ++depth > yaml_max_depth ) return true;
      }
      else if ( ( c == ']' || c == '}' ) && depth > 0 ) { --depth; }
      else if ( c == '"' )
      {
        for ( ++i; i < n && text[i] != '"'; ++i )
          if ( text[i] == '\\' ) ++i;
      }
      else if ( c == '\'' )
      {
        for ( ++i; i < n && text[i] != '\''; ++i ) {}
      }
      else if ( c == '#' && ( i == 0 || text[i - 1] == ' ' || text[i - 1] == '\t' || text[i - 1] == '\n' ) )
      {
        while ( i < n && text[i] != '\n' ) ++i;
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
          GenericContainer & gcm = M[key];
          ok                     = YAML_to_GC( it.value(), gcm, depth + 1, nodes );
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
