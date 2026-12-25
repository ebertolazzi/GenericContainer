/*--------------------------------------------------------------------------*\
 |                                                                          |
 |  Copyright (C) 2013                                                      |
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
// file: GenericContainerSupport.cc
//

#ifdef _MSC_VER
#pragma warning( disable : 4661 )
#endif

#include "GenericContainer/GenericContainer.hh"
#include <charconv>
#include <iomanip>
#include <fstream>
#include <clocale>
#include <cstdlib>
#include <set>

namespace GC_namespace
{

  using std::string;
  using std::vector;


  bool GenericContainer::from_file( string_view file_name )
  {
    string_type const path{ file_name };
    std::ifstream     file( path );
    if ( !file.is_open() ) return false;

    // Utility to check file extension (ASCII case-insensitive: .JSON, .Yml, ...)
    auto ends_with = []( string_view str, string_view suffix ) -> bool
    {
      if ( str.size() < suffix.size() ) return false;
      str.remove_prefix( str.size() - suffix.size() );
      for ( std::size_t i{ 0 }; i < suffix.size(); ++i )
      {
        auto const c{ static_cast<unsigned char>( str[i] ) };
        // `suffix` is always lower case
        if ( ( c >= 'A' && c <= 'Z' ? static_cast<char>( c - 'A' + 'a' ) : static_cast<char>( c ) ) != suffix[i] )
          return false;
      }
      return true;
    };

    // The JSON, YAML and TOML bridges (interfaces/json, interfaces/yaml,
    // interfaces/toml) are compiled directly into this same core target
    // whenever GENERIC_CONTAINER_ENABLE_JSON / _YAML / _TOML are ON (the
    // default) -- see CMakeLists.txt. GENERIC_CONTAINER_HAS_JSON / _YAML /
    // _TOML are defined precisely then, so calling from_json(), from_yaml()
    // or from_toml() here is safe: the symbol is guaranteed to be part of
    // this same library. When a bridge is disabled the call fails with an
    // explicit message instead of silently returning false.
    if ( ends_with( file_name, ".json" ) )
    {
#ifdef GENERIC_CONTAINER_HAS_JSON
      bool const ok = this->from_json( file );
      file.close();
      return ok;
#else
      file.close();
      GC_assert(
        false,
        "GenericContainer::from_file: JSON support is not compiled into this library; "
        "rebuild with GENERIC_CONTAINER_ENABLE_JSON=ON and call from_json() directly"
      );
#endif
    }

    if ( ends_with( file_name, ".yaml" ) || ends_with( file_name, ".yml" ) )
    {
#ifdef GENERIC_CONTAINER_HAS_YAML
      bool const ok = this->from_yaml( file );
      file.close();
      return ok;
#else
      file.close();
      GC_assert(
        false,
        "GenericContainer::from_file: YAML support is not compiled into this library; "
        "rebuild with GENERIC_CONTAINER_ENABLE_YAML=ON and call from_yaml() directly"
      );
#endif
    }

    if ( ends_with( file_name, ".toml" ) )
    {
#ifdef GENERIC_CONTAINER_HAS_TOML
      bool const ok = this->from_toml( file );
      file.close();
      return ok;
#else
      file.close();
      GC_assert(
        false,
        "GenericContainer::from_file: TOML support is not compiled into this library; "
        "rebuild with GENERIC_CONTAINER_ENABLE_TOML=ON and call from_toml() directly"
      );
#endif
    }
    file.close();
    return false;
  }

#ifndef DOXYGEN_SHOULD_SKIP_THIS

  /*
  //   _____     _              _
  //  |_   _|__ | | _____ _ __ (_)_______
  //    | |/ _ \| |/ / _ \ '_ \| |_  / _ \
  //    | | (_) |   <  __/ | | | |/ /  __/
  //    |_|\___/|_|\_\___|_| |_|_/___\___|
  */
  // Tokenizes a string parsing the string using space delimiter (default) or given one.
  // The string is slitted into substrings stored into a vector of strings.
  //
  // Original code by Francesco Biral (francesco.biral@unitn.it)
  static void tokenizeString( string_view const str, vec_string_type & tokens, string_view const delimiters )
  {
    tokens.clear();

    // Skip delimiters at beginning.
    string_type::size_type lastPos = str.find_first_not_of( delimiters, 0 );
    // Find first "non-delimiter".
    string_type::size_type pos = str.find_first_of( delimiters, lastPos );

    while ( string_type::npos != pos || string_type::npos != lastPos )
    {
      // Found a token, add it to the vector.
      tokens.emplace_back( str.substr( lastPos, pos - lastPos ) );
      // Skip delimiters.  Note the "not_of"
      lastPos = str.find_first_not_of( delimiters, pos );
      // Find next "non-delimiter"
      pos = str.find_first_of( delimiters, lastPos );
    }
    // work around for end line delimiters
    if ( !tokens.empty() )
      if ( tokens.back()[0] == '\n' || tokens.back()[0] == '\r' ) tokens.pop_back();
  }

  /*
  //   ___    _____          _   _ _
  //  |_ _|  / / _ \   _   _| |_(_) |___
  //   | |  / / | | | | | | | __| | / __|
  //   | | / /| |_| | | |_| | |_| | \__ \
  //  |___/_/  \___/   \__,_|\__|_|_|___/
  */

  //
  // Comment rule shared by read_formatted_data and read_formatted_data2:
  //
  //  - a comment starts at a comment character which is the first non blank
  //    character of the line or is preceded by a blank (space or tab);
  //  - a line whose first non blank character starts a comment is a comment
  //    line and is skipped;
  //  - on any other line the comment (from its comment character to the end of
  //    the line) is stripped, so `1 2 3  # note` is the data line `1 2 3`;
  //  - a comment character in the middle of a word is NOT a comment, so a
  //    header such as `eff%` or a value such as `5%x` is preserved;
  //  - blank lines (also when only made of blanks) are skipped;
  //  - a trailing '\r' (CRLF files) is removed from every line.
  //
  static std::size_t comment_start( string_view const line, string_view const commentchars )
  {
    for ( std::size_t i{ 0 }; i < line.size(); ++i )
      if ( commentchars.find( line[i] ) != string_view::npos && ( i == 0 || line[i - 1] == ' ' || line[i - 1] == '\t' ) )
        return i;
    return string_view::npos;
  }

  // Value of a decimal token that std::from_chars reported as result_out_of_range.
  // Overflow gives +-inf, underflow gives the correctly signed zero or the
  // subnormal value (some standard libraries, e.g. older libstdc++, also report
  // result_out_of_range for subnormal results).  The token has already been
  // accepted by the std::from_chars syntax (plain decimal, no hex, no locale
  // dependent characters), so strtod is only used as the rounding engine; the
  // locale decimal point is substituted first, which makes the result independent
  // of the current C locale.
  static bool parse_real_out_of_range( string_view const tok, double & value )
  {
    string_type buf{ tok };
    if ( std::lconv const * const lc{ std::localeconv() }; lc != nullptr && lc->decimal_point != nullptr )
    {
      string_view const dp{ lc->decimal_point };
      if ( dp != "." )
        if ( auto const pos{ buf.find( '.' ) }; pos != string_type::npos ) buf.replace( pos, 1, dp );
    }
    char * end{ nullptr };
    value = std::strtod( buf.c_str(), &end );
    return end == buf.c_str() + buf.size();
  }

  // Parse a real number: the whole token must be consumed (no locale involved).
  // Accepts what std::from_chars accepts ("nan", "inf", "infinity", exponents)
  // plus an optional leading '+'.  A finite token whose magnitude is out of the
  // range of double is not an error: it reads as +-inf (overflow) or as the
  // correctly signed 0 / subnormal value (underflow).
#if defined( __APPLE__ ) && defined( __ENVIRONMENT_MAC_OS_X_VERSION_MIN_REQUIRED__ ) && \
  __ENVIRONMENT_MAC_OS_X_VERSION_MIN_REQUIRED__ < 260000
  // Apple's libc++ provides std::from_chars for floating point only from
  // macOS 26: with an older deployment target (mex builds target 13.3) the
  // call does not compile.  Validate the token against the std::from_chars
  // "general" grammar here, then convert it with the locale-independent
  // strtod path above (correctly rounded, like from_chars).
#  define GC_NO_FROM_CHARS_DOUBLE 1

  static bool is_from_chars_real( string_view t )
  {
    auto const lower = []( char c ) { return ( c >= 'A' && c <= 'Z' ) ? char( c - 'A' + 'a' ) : c; };
    auto const iequal = [&lower]( string_view x, string_view y ) {
      if ( x.size() != y.size() ) return false;
      for ( std::size_t i{ 0 }; i < x.size(); ++i )
        if ( lower( x[i] ) != y[i] ) return false;
      return true;
    };
    auto const digit = []( char c ) { return c >= '0' && c <= '9'; };
    if ( !t.empty() && t[0] == '-' ) t.remove_prefix( 1 );
    if ( t.empty() ) return false;
    if ( iequal( t, "inf" ) || iequal( t, "infinity" ) || iequal( t, "nan" ) ) return true;
    if ( t.size() >= 5 && iequal( t.substr( 0, 4 ), "nan(" ) && t.back() == ')' )
    {
      for ( char const c : t.substr( 4, t.size() - 5 ) )
        if ( !( digit( c ) || ( lower( c ) >= 'a' && lower( c ) <= 'z' ) || c == '_' ) ) return false;
      return true;
    }
    std::size_t i{ 0 }, nd{ 0 };
    while ( i < t.size() && digit( t[i] ) ) { ++i; ++nd; }
    if ( i < t.size() && t[i] == '.' )
    {
      ++i;
      while ( i < t.size() && digit( t[i] ) ) { ++i; ++nd; }
    }
    if ( nd == 0 ) return false;
    if ( i < t.size() && ( t[i] == 'e' || t[i] == 'E' ) )
    {
      ++i;
      if ( i < t.size() && ( t[i] == '+' || t[i] == '-' ) ) ++i;
      std::size_t ne{ 0 };
      while ( i < t.size() && digit( t[i] ) ) { ++i; ++ne; }
      if ( ne == 0 ) return false;
    }
    return i == t.size();
  }
#endif

  static bool parse_real( string_view tok, double & value )
  {
    if ( tok.size() > 1 && tok[0] == '+' && tok[1] != '+' && tok[1] != '-' ) tok.remove_prefix( 1 );
    if ( tok.empty() ) return false;
#ifdef GC_NO_FROM_CHARS_DOUBLE
    return is_from_chars_real( tok ) && parse_real_out_of_range( tok, value );
#else
    auto const res{ std::from_chars( tok.data(), tok.data() + tok.size(), value ) };
    if ( res.ec == std::errc::result_out_of_range ) return parse_real_out_of_range( tok, value );
    return res.ec == std::errc() && res.ptr == tok.data() + tok.size();
#endif
  }

  // Remove spaces and tabs around every token and drop the tokens that are
  // empty after that (`1, 2` with delimiter "," reads as the tokens `1` and `2`).
  static void trim_tokens( vec_string_type & tokens )
  {
    std::size_t k{ 0 };
    for ( auto & t : tokens )
    {
      std::size_t const first{ t.find_first_not_of( " \t" ) };
      if ( first == string_type::npos ) continue;
      std::size_t const last{ t.find_last_not_of( " \t" ) };
      if ( first != 0 || last + 1 != t.size() ) t = t.substr( first, last + 1 - first );
      if ( &tokens[k] != &t ) tokens[k] = std::move( t );
      ++k;
    }
    tokens.resize( k );
  }

  static double
  parse_real_or_throw( string_view const tok, string_view const who, std::size_t const line_number )
  {
    double value{ 0 };
    GC_assert(
      parse_real( tok, value ),
      "{}, line {}: invalid number `{}'",
      who, line_number, tok
    );
    return value;
  }

  static std::size_t get_line_and_skip_comments2(
    istream_type &     stream,
    string_type &      line,
    string_view const  commentchars,
    GenericContainer * ptr_pars )
  {
    std::size_t nl{ 0 };
    while ( true )
    {
      if ( !std::getline( stream, line ) )
      {
        line.clear();
        return 0;
      }
      ++nl;
      if ( !line.empty() && line.back() == '\r' ) line.pop_back();
      std::size_t const first{ line.find_first_not_of( " \t" ) };
      if ( first == string_type::npos ) continue;  // blank line
      std::size_t const cs{ comment_start( line, commentchars ) };
      if ( cs == first )  // comment line
      {
        if ( ptr_pars != nullptr && line.length() > first + 2 && line[first + 1] == '!' )
        {
          vec_string_type a_eq_b;
          tokenizeString( string_view( line ).substr( first + 2 ), a_eq_b, "=" );
          if ( a_eq_b.size() > 1 )
          {
            // parse parameter value = data
            string lhs = a_eq_b[0];
            string rhs = a_eq_b[1];
            // trim
            if ( size_t const endpos{ lhs.find_last_not_of( " \t" ) }; string::npos != endpos )
              lhs = lhs.substr( 0, endpos + 1 );
            if ( size_t const startpos{ lhs.find_first_not_of( " \t" ) }; string::npos != startpos )
              lhs = lhs.substr( startpos );
            // trim
            if ( size_t const endpos{ rhs.find_last_not_of( " \t" ) }; string::npos != endpos )
              rhs = rhs.substr( 0, endpos + 1 );
            if ( size_t const startpos{ rhs.find_first_not_of( " \t" ) }; string::npos != startpos )
              rhs = rhs.substr( startpos );
            double value;
            if ( parse_real( rhs, value ) )
              ( *ptr_pars )[lhs] = value;
            else
              ( *ptr_pars )[lhs] = rhs;
          }
        }
        continue;
      }
      if ( cs != string_type::npos ) line.erase( cs );  // trailing comment
      return nl;
    }
  }

  static std::size_t
  get_line_and_skip_comments( istream_type & stream, string_type & line, string_view const commentchars )
  {
    return get_line_and_skip_comments2( stream, line, commentchars, nullptr );
  }

#endif

  // -------------------------------------------------------
  // original code by Francesco Biral (francesco.biral@unitn.it)
  GenericContainer const & GenericContainer::write_formatted_data( ostream_type & stream, char const delimiter ) const
  {
    GC_assert( this->exists( "headers" ), "write_formatted_data, missing field `headers` in container" );
    GC_assert( this->exists( "data" ), "write_formatted_data, missing field `data` in container" );
    GenericContainer const & data = ( *this )( "data" );
    vec_string_type const &  headers =
      ( *this )( "headers" ).get_vec_string( "write_formatted_data, `header` field must be `vec_string_type`" );
    if ( ( *this )( "data" ).get_type() == GC_type::MAT_REAL )
      write_table( headers, data.get_mat_real(), stream, delimiter );
    else
      write_table( headers, data.get_vector(), stream, delimiter );
    return *this;
  }

  // -------------------------------------------------------
  // original code by Francesco Biral (francesco.biral@unitn.it)
  GenericContainer & GenericContainer::read_formatted_data(
    istream_type & stream,
    char const     commentChars[],
    char const     delimiters[] )
  {
    // read a line
    string_type line;

    // everything is parsed into a temporary and moved into *this only on success
    // (strong guarantee: on a parse error *this is left untouched)
    GenericContainer result;
    result.set_map();
    GenericContainer & tmp     = result["headers"];
    vec_string_type &  headers = tmp.set_vec_string();

    // reading header line
    std::size_t nline{ get_line_and_skip_comments( stream, line, commentChars ) };  // read  line
    tokenizeString( line, headers, delimiters );                                 // tokenize line
    trim_tokens( headers );
    std::size_t const ncol{ static_cast<std::size_t>( headers.size() ) };

    vector_type & data{ result["data"].set_vector( ncol ) };
    for ( std::size_t icol{ 0 }; icol < ncol; ++icol ) data[icol].set_vec_real();

    // read data by line
    std::size_t        nread;
    vec_string_type tokens;
    while ( ( nread = get_line_and_skip_comments( stream, line, commentChars ) ) > 0 )
    {
      nline += nread;

      // read line and convert into vector of strings
      tokenizeString( line, tokens, delimiters );
      trim_tokens( tokens );
      if ( tokens.empty() ) continue;  // line made only of delimiters

      GC_assert(
        static_cast<std::size_t>( tokens.size() ) == ncol,
        "read_formatted_data, in reading line: {} expected {} found: {}",
        nline, ncol, tokens.size()
      );

      // store data in row vector
      for ( std::size_t icol = 0; icol < ncol; ++icol )
        data[icol].get_vec_real().push_back( parse_real_or_throw( tokens[icol], "read_formatted_data", nline ) );
    }
    *this = std::move( result );
    return *this;
  }

  // -------------------------------------------------------
  // original code by Francesco Biral (francesco.biral@unitn.it)
  GenericContainer & GenericContainer::read_formatted_data2(
    istream_type &   stream,
    char const       commentChars[],
    char const       delimiters[],
    GenericContainer ptr_pars[] )
  {
    // read a line
    string_type line;

    // everything (table and `#!name = value` parameters) is parsed into temporaries
    // and moved into *this and *ptr_pars only on success (strong guarantee)
    GenericContainer result;
    GenericContainer pars;
    result.set_map();
    GenericContainer & tmp     = result["headers"];
    vec_string_type &  headers = tmp.set_vec_string();

    // reading header line
    auto nline{ get_line_and_skip_comments2( stream, line, commentChars, ptr_pars != nullptr ? &pars : nullptr ) };  // read  line
    tokenizeString( line, headers, delimiters );                                        // tokenize line
    trim_tokens( headers );
    auto const ncol{ static_cast<std::size_t>( headers.size() ) };

    {
      std::set<string_view> seen;
      for ( auto const & h : headers )
        GC_assert(
          seen.insert( h ).second,
          "read_formatted_data2, line {}: duplicate column header `{}'",
          nline, h
        );
    }

    vector<vec_real_type *> pcolumns( ncol );

    GenericContainer & data = result["data"];
    for ( std::size_t icol = 0; icol < ncol; ++icol )
    {
      GenericContainer & ICOL = data[headers[icol]];
      ICOL.set_vec_real();
      pcolumns[icol] = &ICOL.get_vec_real();
    }

    // read data by line
    std::size_t        nread;
    vec_string_type tokens;
    while ( ( nread = get_line_and_skip_comments2( stream, line, commentChars, ptr_pars != nullptr ? &pars : nullptr ) ) > 0 )
    {
      nline += nread;

      // read line and convert into vector of strings
      tokenizeString( line, tokens, delimiters );
      trim_tokens( tokens );
      if ( tokens.empty() ) continue;  // line made only of delimiters

      GC_assert(
        static_cast<std::size_t>( tokens.size() ) == ncol,
        "read_formatted_data2, in reading line: {} expected {} found: {}",
        nline, ncol, tokens.size()
      );

      // store data in row vector
      for ( std::size_t icol = 0; icol < ncol; ++icol )
        pcolumns[icol]->push_back( parse_real_or_throw( tokens[icol], "read_formatted_data2", nline ) );
    }

    // success: publish the parameters (merged into a copy first, so that a failure
    // in the merge leaves *ptr_pars untouched) and then the table
    if ( ptr_pars != nullptr && pars.get_type() == GC_type::MAP )
    {
      GenericContainer merged{ *ptr_pars };
      for ( auto & kv : pars.get_map() ) merged[kv.first] = std::move( kv.second );
      *ptr_pars = std::move( merged );
    }
    *this = std::move( result );
    return *this;
  }

  GenericContainer & GenericContainer::read_formatted_data(
    char const fname[],
    char const commentChars[],
    char const delimiters[] )
  {
    std::ifstream file( fname );
    GC_assert( file.good(), "read_formatted_data, failed to open file: ``{}''", fname );
    return read_formatted_data( file, commentChars, delimiters );
  }

  GenericContainer & GenericContainer::read_formatted_data2(
    char const       fname[],
    char const       commentChars[],
    char const       delimiters[],
    GenericContainer ptr_pars[] )
  {
    std::ifstream file( fname );
    GC_assert( file.good(), "read_formatted_data2, failed to open file: ``{}''", fname );
    return read_formatted_data2( file, commentChars, delimiters, ptr_pars );
  }

}  // namespace GC_namespace

//
// eof: GenericContainerSupport.cc
//
