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
// file: to_yaml.cc
//

#include "GenericContainer/GenericContainer.hh"
#include <iomanip>
#include <cmath>

#ifdef __clang__
#pragma clang diagnostic ignored "-Wc++98-compat"
#pragma clang diagnostic ignored "-Wexit-time-destructors"
#pragma clang diagnostic ignored "-Wglobal-constructors"
#pragma clang diagnostic ignored "-Wcovered-switch-default"
#pragma clang diagnostic ignored "-Wsign-conversion"
#pragma clang diagnostic ignored "-Wshorten-64-to-32"
#endif

#include <charconv>
#include <cctype>
#include <complex>
#include <fstream>
#include <sstream>
#include <string>
#include <type_traits>

namespace GC_namespace
{

  // ---------------------------------------------------------------------------
  // Formatting helpers. They never touch the formatting state (flags, precision,
  // locale) of the caller's stream: numbers are converted with std::to_string /
  // std::to_chars and written as plain text.
  // ---------------------------------------------------------------------------

  //! YAML 1.2 core-schema float, round-trip exact (shortest representation that
  //! reads back to the same double). Always a float token (never an integer), and
  //! NaN/Inf written as .nan / .inf / -.inf.
  static void yaml_write_real( ostream_type & stream, double const x )
  {
    if ( std::isnan( x ) ) { stream << ".nan"; return; }
    if ( std::isinf( x ) ) { stream << ( x < 0 ? "-.inf" : ".inf" ); return; }
    char                 buf[64];
    auto const           res{ std::to_chars( buf, buf + sizeof( buf ), x ) };
    std::string          txt( buf, res.ptr );
    if ( txt.find( '.' ) == std::string::npos )
    {
      // "1" -> "1.0", "1e+20" -> "1.0e+20"
      auto const e{ txt.find( 'e' ) };
      if ( e == std::string::npos ) txt += ".0";
      else txt.insert( e, ".0" );
    }
    stream << txt;
  }

  //! Complex numbers are written as the single-key mapping `{ $complex: [ re, im ] }`
  //! (the same `$`-tag convention used by the TOML bridge for matrices);
  //! from_yaml decodes it back to a complex.
  static void yaml_write_complex( ostream_type & stream, complex_type const & c )
  {
    stream << "{ $complex: [ ";
    yaml_write_real( stream, c.real() );
    stream << ", ";
    yaml_write_real( stream, c.imag() );
    stream << " ] }";
  }

  template <std::integral T> static void yaml_item( ostream_type & stream, T const v ) { stream << std::to_string( v ); }
  static void yaml_item( ostream_type & stream, double const v ) { yaml_write_real( stream, v ); }
  static void yaml_item( ostream_type & stream, complex_type const & v ) { yaml_write_complex( stream, v ); }

  //! Map keys are written plain only when that is unambiguous; otherwise quoted.
  static void yaml_write_key( ostream_type & stream, string const & key )
  {
    bool plain{ !key.empty() };
    if ( plain )
    {
      unsigned char const c0{ static_cast<unsigned char>( key[0] ) };
      plain = std::isalpha( c0 ) != 0 || c0 == '_';
    }
    for ( char const ch : key )
    {
      unsigned char const c{ static_cast<unsigned char>( ch ) };
      if ( !( std::isalnum( c ) != 0 || c == '_' || c == '-' || c == '.' ) ) { plain = false; break; }
    }
    if ( plain )
    {
      string low;
      for ( char const ch : key ) low += static_cast<char>( std::tolower( static_cast<unsigned char>( ch ) ) );
      for ( char const * w : { "true", "false", "null", "yes", "no", "on", "off", "y", "n", "nan", "inf" } )
        if ( low == w ) { plain = false; break; }
    }
    if ( plain ) stream << key;
    else string_escape( stream, key );
  }

  static string yaml_pointer( void const * p )
  {
    std::ostringstream ss;
    ss << std::hex << std::showbase << reinterpret_cast<std::uintptr_t>( p );
    return ss.str();
  }

  /*
  //   _                                 _
  //  | |_ ___     _   _  __ _ _ __ ___ | |
  //  | __/ _ \   | | | |/ _` | '_ ` _ \| |
  //  | || (_) |  | |_| | (_| | | | | | | |
  //   \__\___/____\__, |\__,_|_| |_| |_|_|
  //         |_____|___/
  */

  void GenericContainer::to_yaml( ostream_type & stream, string_view prefix ) const
  {
    switch ( get_type() )
    {
      case GC_type::NOTYPE: stream << "null\n"; break;
      case GC_type::BOOL: stream << ( _b() ? "true" : "false" ) << '\n'; break;
      case GC_type::INTEGER: yaml_item( stream, _i() ); stream << '\n'; break;
      case GC_type::LONG: yaml_item( stream, _l() ); stream << '\n'; break;
      case GC_type::REAL: yaml_item( stream, _r() ); stream << '\n'; break;
      case GC_type::COMPLEX: yaml_item( stream, _c() ); stream << '\n'; break;
      case GC_type::STRING:
        string_escape( stream, _s() );
        stream << '\n';
        break;
      case GC_type::VEC_BOOL:
      {
        vec_bool_type const & v{ _v_b() };
        char const *          pre = "[ ";
        for ( bool vi : v )
        {
          stream << pre << ( vi ? "true" : "false" );
          pre = ", ";
        }
        stream << " ]\n";
        break;
      }
#define GC_PRINT_VECTOR       \
  char const * pre = "[ ";    \
  for ( auto const & vi : v ) \
  {                           \
    stream << pre;            \
    yaml_item( stream, vi );  \
    pre = ", ";               \
  }                           \
  stream << " ]\n"
      case GC_type::VEC_INTEGER:
      {
        vec_int_type const & v{ _v_i() };
        GC_PRINT_VECTOR;
        break;
      }
      case GC_type::VEC_LONG:
      {
        vec_long_type const & v{ _v_l() };
        GC_PRINT_VECTOR;
        break;
      }
      case GC_type::VEC_REAL:
      {
        vec_real_type const & v{ _v_r() };
        GC_PRINT_VECTOR;
        break;
      }
      case GC_type::VEC_COMPLEX:
      {
        vec_complex_type const & v{ _v_c() };
        GC_PRINT_VECTOR;
        break;
      }
      case GC_type::VEC_STRING:
      {
        vec_string_type const & v{ _v_s() };
        char const *            pre = "[ ";
        for ( auto const & vi : v )
        {
          stream << pre;
          string_escape( stream, vi );
          pre = ", ";
        }
        stream << " ]\n";
        break;
      }
      case GC_type::VECTOR:
      {
        vector_type const & v{ _v() };
        string              prefix2{ prefix };
        prefix2 += "  ";
        if ( v.empty() ) { stream << "null\n"; }
        else
        {
          stream << '\n';
          for ( auto const & vi : v )
          {
            stream << prefix << "- ";
            vi.to_yaml( stream, prefix2 );
          }
        }
        break;
      }
      case GC_type::MAP:
      {
        map_type const & m{ _m() };
        if ( m.empty() ) { stream << "null\n"; }
        else
        {
          stream << '\n';
          string prefix2{ prefix };
          prefix2 += "  ";
          for ( auto const & im : m )
          {
            stream << prefix;
            yaml_write_key( stream, im.first );
            stream << ": ";
            im.second.to_yaml( stream, prefix2 );
          }
        }
        break;
      }
#define GC_PRINT_MATRIX                  \
  std::size_t NR{ M.num_rows() };           \
  std::size_t NC{ M.num_cols() };           \
  stream << '\n';                        \
  for ( std::size_t j{ 0 }; j < NC; ++j )   \
  {                                      \
    stream << prefix;                    \
    char const * pre = "- [ ";           \
    for ( std::size_t i{ 0 }; i < NR; ++i ) \
    {                                    \
      stream << pre;                     \
      yaml_item( stream, M( i, j ) );    \
      pre = ", ";                        \
    }                                    \
    stream << " ]\n";                    \
  }

#define GC_PRINT_MATRIXT                                 \
  std::size_t NR{ M.num_rows() };                           \
  std::size_t NC{ M.num_cols() };                           \
  stream << '\n';                                        \
  for ( std::size_t i{ 0 }; i < NR; ++i ) stream << prefix; \
  char const * pre = "- [ ";                             \
  for ( std::size_t j{ 0 }; j < NC; ++j )                   \
  {                                                      \
    {                                                    \
      stream << pre << M( i, j );                        \
      pre = ", ";                                        \
    }                                                    \
    stream << " ]\n";                                    \
  }

      case GC_type::MAT_INTEGER:
      {
        mat_int_type const & M{ _m_i() };
        GC_PRINT_MATRIX;
        break;
      }
      case GC_type::MAT_LONG:
      {
        mat_long_type const & M{ _m_l() };
        GC_PRINT_MATRIX;
        break;
      }
      case GC_type::MAT_REAL:
      {
        mat_real_type const & M{ _m_r() };
        GC_PRINT_MATRIX;
        break;
      }
      case GC_type::MAT_COMPLEX:
      {
        mat_complex_type const & M{ _m_c() };
        GC_PRINT_MATRIX;
        break;
      }
      case GC_type::POINTER:
        stream << yaml_pointer( _p() ) << '\n';
        break;
      case GC_type::VEC_POINTER:
      {
        vec_pointer_type const & V = this->get_vec_pointer( "" );
        stream << '\n';
        for ( auto const & vi : V )
        {
          stream << prefix << "- " << yaml_pointer( vi ) << '\n';
        }
        break;
      }
    }
  }
}  // namespace GC_namespace

//
// eof: to_yaml.cc
//
