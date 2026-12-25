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
// YAML text -> GenericContainer (fkYAML parser). Behaviour worth knowing:
//  - the input must be valid UTF-8 without NUL bytes (UTF-16/32 inputs are rejected);
//  - a single document is accepted: an input with more than one document (`---` separated)
//    fails with a message instead of silently dropping the others;
//  - resource limits (nesting depth, materialised nodes, materialised scalar bytes), see
//    yaml_max_depth, yaml_max_nodes, yaml_max_scalar_bytes; on failure the container is untouched;
//  - YAML has one integer type: integers that fit in 32 bits become INTEGER, the others LONG
//    (so a LONG / VEC_LONG / MAT_LONG written by to_yaml comes back as INTEGER types when all
//    the values fit in 32 bits);
//  - a map with the single key `$complex` (a pair of numbers) or `$mat_integer`, `$mat_long`,
//    `$mat_real`, `$mat_complex` (`[ nrows, ncols ]` with a zero dimension) is decoded as the
//    tagged value (complex number, empty matrix), so a GC map that has exactly such a key
//    reads back as the tagged value; a malformed tag is read as an ordinary map;
//  - `[ ... ]` sequences of numbers are read as VECTOR of scalars and then collapsed
//    to the most specific vector / matrix type.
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
  //! materialised nodes, the total number of materialised scalar bytes (strings and
  //! keys, 256 MiB) and the nesting depth (recursion) are therefore capped.
  //! Exceeding any limit makes from_yaml fail cleanly (return false, message on std::cerr).
  static constexpr std::size_t yaml_max_depth        = 512;
  static constexpr std::size_t yaml_max_nodes        = std::size_t( 1 ) << 22;  // 4'194'304
  static constexpr std::size_t yaml_max_scalar_bytes = std::size_t( 1 ) << 28;  // 256 MiB

  //! Strict UTF-8 validation of the whole text (no overlong forms, no surrogates, at most
  //! U+10FFFF) and rejection of NUL bytes. fkYAML reads the continuation bytes of a
  //! multi-byte sequence without checking that they exist (a truncated sequence at the end
  //! of the buffer is read out of bounds), and it switches to its UTF-16/UTF-32 readers
  //! (same problem on odd lengths) when the text starts with a UTF-16/32 BOM or with an
  //! ASCII character followed by a NUL: so the text must be valid UTF-8 without NULs
  //! before it is handed to fkYAML. A UTF-8 BOM is accepted.
  static bool yaml_valid_utf8( string const & text )
  {
    std::size_t const n{ text.size() };
    std::size_t       i{ 0 };
    auto const        u{ [&]( std::size_t const k ) { return static_cast<unsigned char>( text[k] ); } };
    auto const        cont{ [&]( std::size_t const k, unsigned char const lo = 0x80, unsigned char const hi = 0xBF )
                            { return k < n && u( k ) >= lo && u( k ) <= hi; } };
    while ( i < n )
    {
      unsigned char const c{ u( i ) };
      if ( c == 0 ) return false;
      if ( c < 0x80 ) { ++i; continue; }
      if ( c >= 0xC2 && c <= 0xDF ) { if ( !cont( i + 1 ) ) return false; i += 2; continue; }
      if ( c >= 0xE0 && c <= 0xEF )
      {
        unsigned char const lo{ c == 0xE0 ? static_cast<unsigned char>( 0xA0 ) : static_cast<unsigned char>( 0x80 ) };
        unsigned char const hi{ c == 0xED ? static_cast<unsigned char>( 0x9F ) : static_cast<unsigned char>( 0xBF ) };
        if ( !cont( i + 1, lo, hi ) || !cont( i + 2 ) ) return false;
        i += 3;
        continue;
      }
      if ( c >= 0xF0 && c <= 0xF4 )
      {
        unsigned char const lo{ c == 0xF0 ? static_cast<unsigned char>( 0x90 ) : static_cast<unsigned char>( 0x80 ) };
        unsigned char const hi{ c == 0xF4 ? static_cast<unsigned char>( 0x8F ) : static_cast<unsigned char>( 0xBF ) };
        if ( !cont( i + 1, lo, hi ) || !cont( i + 2 ) || !cont( i + 3 ) ) return false;
        i += 4;
        continue;
      }
      return false;
    }
    return true;
  }

  //! Block-indentation scanner used by yaml_text_too_deep. It processes the text line by
  //! line (on demand, up to a given offset) and keeps the stack of the distinct indentation
  //! columns, whose size is the estimated block depth of the last line processed.
  //!  - lines made only of spaces, tabs and a comment are ignored (they say nothing about
  //!    the indentation);
  //!  - a line whose indentation contains a tab does not pop the stack (it can only
  //!    increase the estimate);
  //!  - `---` / `...` followed by a blank at column 0 is skipped (the content after it, as
  //!    in `--- - - - a`, is counted);
  //!  - `- ` / `? ` indicators of a line count one level each;
  //!  - a `- ` item that follows a line ending with `key:` (no value) at or before the column
  //!    of that key counts as an additional level: a sequence written at the same column as the
  //!    key it belongs to (`a:` then `- b` at the same column), but also fkYAML's reading of
  //!    `- a:` / `- a:` / ... (items with a null value) as nested.
  struct yaml_block_scan
  {
    string const &           text;
    std::size_t              n;
    std::vector<std::size_t> cols;
    std::size_t              next{ 0 };
    bool                     key_open{ false };  // previous content line ends with ':'
    std::size_t              key_col{ 0 };       // column of the content of that line

    explicit yaml_block_scan( string const & t ) : text( t ), n( t.size() ) {}

    static bool is_blank( char const ch ) { return ch == ' ' || ch == '\t'; }
    bool        ends_token( std::size_t const k ) const
    {
      return k >= n || is_blank( text[k] ) || text[k] == '\n' || text[k] == '\r';
    }
    std::size_t depth() const { return cols.size(); }

    //! Processes every line starting at or before `pos`. Returns false if the estimate exceeded the limit.
    bool advance( std::size_t const pos )
    {
      while ( next < n && next <= pos )
      {
        std::size_t const i{ next };
        std::size_t       eol{ text.find( '\n', i ) };
        if ( eol == string::npos ) eol = n;
        next = eol + 1;
        std::size_t p{ i };
        bool        tab{ false };
        while ( p < eol && is_blank( text[p] ) )
        {
          if ( text[p] == '\t' ) tab = true;
          ++p;
        }
        if ( p >= eol || text[p] == '#' || text[p] == '\r' ) continue;  // blank or comment line
        std::size_t col{ p - i };
        if ( !tab )
          while ( !cols.empty() && cols.back() > col ) cols.pop_back();
        // previous line is `key:` with no value and this line is a `- ` item at or before the column of that
        // key: written at the key column it is the value of the key (compact sequence); fkYAML also nests
        // `- a:` / `- a:` items (null values) into each other, so it counts one more level in both cases
        bool compact_value{ key_open && !tab && col <= key_col };
        // document marker at column 0
        if ( col == 0 && p + 2 < eol + 1 && ( text[p] == '-' || text[p] == '.' ) && text.compare( p, 3, text[p] == '-' ? "---" : "..." ) == 0 &&
             ends_token( p + 3 ) )
        {
          p += 3;
          while ( p < eol && is_blank( text[p] ) ) ++p;
          compact_value = false;
          if ( cols.empty() ) cols.push_back( 0 );
          if ( p >= eol || text[p] == '#' || text[p] == '\r' )
          {
            key_open = false;
            continue;
          }
          col = p - i;
        }
        if ( cols.empty() || col > cols.back() ) cols.push_back( col );
        else if ( compact_value && text[p] == '-' && ends_token( p + 1 ) ) cols.push_back( col );
        while ( p < eol && ( text[p] == '-' || text[p] == '?' ) && ends_token( p + 1 ) )
        {
          ++p;
          while ( p < eol && is_blank( text[p] ) ) ++p;
          if ( p >= eol || text[p] == '#' || text[p] == '\r' ) break;
          col = p - i;
          if ( col > cols.back() ) cols.push_back( col );
        }
        if ( cols.size() > yaml_max_depth ) return false;
        // does the line end with a `key:` (comment and trailing blanks removed)?
        std::size_t e{ eol };
        for ( std::size_t k{ p }; k < eol; ++k )
          if ( text[k] == '#' && is_blank( text[k - 1] ) ) { e = k; break; }
        while ( e > p && ( is_blank( text[e - 1] ) || text[e - 1] == '\r' ) ) --e;
        key_open = e > p && text[e - 1] == ':';
        key_col  = cols.back();
      }
      return true;
    }
  };

  //! Cheap pre-scan of the raw text: true if the nesting of the document exceeds
  //! yaml_max_depth, either as flow brackets `[` `{` or as block indentation
  //! (`a:\n  a:\n    a:` ..., `- - - ...`), or as a sum of the two (a flow collection
  //! opened in a block line of depth d is counted from d). fkYAML itself overflows the
  //! stack (SIGSEGV) on ~10^4..10^5 nested levels, before any check on the node tree can
  //! run, so the limit must also be enforced on the text. This is not a YAML parser: it is
  //! written so that every approximation can only OVER-estimate the depth (a document whose
  //! real depth is above the limit is never accepted); the price is that a few exotic
  //! documents (hundreds of unbalanced `[` at the start of literal block-scalar lines)
  //! are rejected.
  //!  - Block depth: see yaml_block_scan (quote blind, counted on every line).
  //!  - Flow depth: `[`/`{` count only where a token can start (line start, after `: `,
  //!    `- `, `? `, `,`, `---`, `...`, anchors/tags and inside flow brackets); in block
  //!    context a `[` in the middle of a plain scalar (`a: x[[[`) is text. A quote opens a
  //!    quoted scalar only at a token start (`a: it's` is a plain scalar) and only a quoted
  //!    scalar closed on the same line is skipped; a quote left open at the end of the line
  //!    switches to a mode that counts openers and closers (never below the depth at the
  //!    quote opening) and ignores comments, until the quote is closed, where the depth is
  //!    restored to its value at the quote opening (the brackets of a quoted scalar are text).
  static bool yaml_text_too_deep( string const & text )
  {
    std::size_t const n{ text.size() };
    auto const        is_blank{ []( char const ch ) { return ch == ' ' || ch == '\t'; } };
    auto const        ends_token{ [&]( std::size_t const k ) { return k >= n || is_blank( text[k] ) || text[k] == '\n' || text[k] == '\r'; } };

    yaml_block_scan blk( text );
    std::size_t     base{ 0 };    // block depth of the line where the outermost flow collection starts
    std::size_t     depth{ 0 };   // flow depth
    std::size_t     qdepth{ 0 };  // flow depth at the opening of the multi-line quote
    bool            tok{ true };  // a token (scalar, collection, quoted scalar) can start here
    bool            adj{ false }; // previous token was a quoted scalar or a flow collection (JSON-like `"k":v`)
    char            mlq{ 0 };     // quote of an unterminated (multi-line) quoted scalar
    // true if one more flow level is too deep
    auto const open_flow{ [&]( std::size_t const i )
                          {
                            if ( depth == 0 )
                            {
                              if ( !blk.advance( i ) ) return true;
                              base = blk.depth();
                            }
                            ++depth;
                            return base + depth > yaml_max_depth;
                          } };
    for ( std::size_t i{ 0 }; i < n; ++i )
    {
      char const c{ text[i] };
      if ( mlq != 0 )
      {
        if ( mlq == '"' && c == '\\' ) ++i;
        else if ( c == mlq )
        {
          if ( mlq == '\'' && i + 1 < n && text[i + 1] == '\'' ) ++i;
          else { mlq = 0; tok = false; adj = true; depth = qdepth; }
        }
        else if ( c == '[' || c == '{' ) { if ( open_flow( i ) ) return true; }
        else if ( ( c == ']' || c == '}' ) && depth > qdepth ) --depth;
        continue;
      }
      // document start / end marker at column 0: a token (e.g. a flow collection) can follow
      if ( ( c == '-' || c == '.' ) && ( i == 0 || text[i - 1] == '\n' ) && i + 2 < n && text[i + 1] == c && text[i + 2] == c && ends_token( i + 3 ) )
      {
        i += 2;
        tok = true;
        adj = false;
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
            else { mlq = c; qdepth = depth; adj = false; }
          }
          else { adj = false; }
          tok = false;
          break;
        case '[':
        case '{':
          if ( depth > 0 || tok )
          {
            if ( open_flow( i ) ) return true;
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
          if ( tok )  // anchor / tag: properties of the token that follows (they end at a blank or a flow indicator)
          {
            while ( i + 1 < n && !ends_token( i + 1 ) && text[i + 1] != '[' && text[i + 1] != ']' && text[i + 1] != '{' &&
                    text[i + 1] != '}' && text[i + 1] != ',' )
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
    // block-only documents (no flow collection) and the lines after the last one
    return !blk.advance( n );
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

  //! Adds `len` bytes to the budget of materialised scalar bytes; false (with a message) when
  //! the total would exceed yaml_max_scalar_bytes.
  static bool yaml_charge( std::size_t & bytes, std::size_t const len )
  {
    if ( len > yaml_max_scalar_bytes - bytes )
    {
      std::cerr << "GenericContainer::from_yaml: document too large (more than " << yaml_max_scalar_bytes
                << " bytes of scalars once aliases are expanded)\n";
      return false;
    }
    bytes += len;
    return true;
  }

  static bool
  YAML_to_GC( fkyaml::node const & node, GenericContainer & gc, std::size_t const depth, std::size_t & nodes, std::size_t & bytes )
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
        string const & str{ node.as_str() };
        ok = yaml_charge( bytes, str.size() );
        if ( ok ) gc.set_string( str );
        break;
      }
      case fkyaml::node_type::SEQUENCE:
      {
        size_t        N{ node.size() };
        vector_type & V{ gc.set_vector( static_cast<unsigned>( N ) ) };
        for ( size_t i{ 0 }; ok && i < N; ++i ) ok = YAML_to_GC( node[i], V[i], depth + 1, nodes, bytes );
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
          ok = yaml_charge( bytes, key.size() );
          if ( !ok ) break;
          // keys of different YAML types can collapse to the same text ({1: a, 1.0: b} is not
          // a duplicate for YAML, but it is for a string keyed map): never overwrite silently
          auto [pos, inserted] = M.try_emplace( key );
          if ( !inserted )
          {
            std::cerr << "GenericContainer::from_yaml: duplicate mapping key \"" << key << "\"\n";
            ok = false;
            break;
          }
          ok = YAML_to_GC( it.value(), pos->second, depth + 1, nodes, bytes );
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
      if ( !yaml_valid_utf8( text ) )
      {
        std::cerr << "GenericContainer::from_yaml: the input is not valid UTF-8 (or contains NUL bytes)\n";
        return false;
      }
      // only a single document is accepted: silently dropping the others would lose data
      // (parentheses on purpose: braces would build a one-element vector holding a sequence node)
      std::vector<fkyaml::node> docs( fkyaml::node::deserialize_docs( text ) );
      if ( docs.size() != 1 )
      {
        std::cerr << "GenericContainer::from_yaml: the input contains " << docs.size()
                  << " YAML documents, only a single document is supported\n";
        return false;
      }
      fkyaml::node const & root{ docs.front() };
      GenericContainer     tmp;
      std::size_t          nodes{ 0 };
      std::size_t          bytes{ 0 };
      ok = YAML_to_GC( root, tmp, 0, nodes, bytes );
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
