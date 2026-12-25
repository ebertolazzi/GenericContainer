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
// file: to_toml.cc
//
//
// Round trip notes: TOML has a single integer type, so a LONG / VEC_LONG / MAT_LONG whose values
// fit in 32 bits is read back as INTEGER / VEC_INTEGER / MAT_INTEGER. A table with the single key
// `$complex`, `$vec_complex` or `$mat_integer` / `$mat_long` / `$mat_real` / `$mat_complex` is
// decoded as the tagged value at any level and also at the document root, so a GC map with exactly
// such a key reads back as the tagged value. No format change.
//

#ifdef _MSC_VER
#pragma warning( disable : 4267 )
#pragma warning( disable : 4244 )
#endif

#include "GenericContainer/GenericContainer.hh"
#include <iomanip>
#include <cmath>

#ifdef __clang__
#pragma clang diagnostic ignored "-Wexit-time-destructors"
#pragma clang diagnostic ignored "-Wglobal-constructors"
#pragma clang diagnostic ignored "-Wcovered-switch-default"
#pragma clang diagnostic ignored "-Wdocumentation-unknown-command"
#pragma clang diagnostic ignored "-Wdeprecated-copy-with-user-provided-dtor"
#pragma clang diagnostic ignored "-Wshadow-field-in-constructor"
#pragma clang diagnostic ignored "-Wdeprecated-literal-operator"
#pragma clang diagnostic ignored "-Wdocumentation-unknown-command"
#endif


#include <fstream>
#include <memory>

#include "toml++/toml.hpp"

namespace GC_namespace
{

  /*
  //   _          _                  _
  //  | |_ ___   | |_ ___  _ __ ___ | |
  //  | __/ _ \  | __/ _ \| '_ ` _ \| |
  //  | || (_) | | || (_) | | | | | | |
  //   \__\___/___\__\___/|_| |_| |_|_|
  //         |_____|
  */

#define NEW_UNIQUE( T, V ) std::make_unique<T>( T{ V } )
#define NEW_UNIQUE2( T, V1, V2 ) std::make_unique<T>( T{ V1, V2 } )
#define DEF_UNIQUE( T ) std::unique_ptr<T> node( std::make_unique<T>( T{} ) )

  //! Conversion of a GenericContainer into a toml++ node tree.
  //!
  //! Encodings that have no native TOML type (tag tables, `$`-prefixed single-key tables):
  //!   COMPLEX      { "$complex" = [ re, im ] }
  //!   VEC_COMPLEX  { "$vec_complex" = { "$data_real" = [ ... ], "$data_imag" = [ ... ] } }
  //!   MAT_*        { "$mat_<type>" = { "$nrows", "$ncols", "$data" ( or $data_real / $data_imag ) } }
  //! TOML has no null: a NOTYPE value returns nullptr. The caller skips it when it is
  //! a map value (the key is simply absent) and sets `ok = false` when it is a vector
  //! element (skipping it would shift the indices of the following elements).
  static std::unique_ptr<toml::node> GC_to_TOML( GenericContainer const & gc, bool & ok )
  {
    std::unique_ptr<toml::array> empty;
    switch ( gc.get_type() )
    {
      case GC_type::NOTYPE: return empty;
      case GC_type::BOOL: return NEW_UNIQUE( toml::value<bool>, gc.get_bool() );
      case GC_type::INTEGER: return NEW_UNIQUE( toml::value<int64_t>, gc.get_int() );
      case GC_type::LONG: return NEW_UNIQUE( toml::value<int64_t>, gc.get_long() );
      case GC_type::REAL: return NEW_UNIQUE( toml::value<double>, gc.get_real() );
      case GC_type::COMPLEX:
      {
        real_type re, im;
        gc.get_complex_number( re, im );
        DEF_UNIQUE( toml::table );
        node->as_table()->insert( "$complex", toml::array{ re, im } );
        return node;
      }
      case GC_type::STRING: return NEW_UNIQUE( toml::value<std::string>, gc.get_string() );
      case GC_type::VEC_BOOL:
      {
        DEF_UNIQUE( toml::array );
        for ( bool vi : gc.get_vec_bool() ) node->as_array()->push_back( vi );
        return node;
        break;
      }
      case GC_type::VEC_INTEGER:
      {
        DEF_UNIQUE( toml::array );
        for ( auto vi : gc.get_vec_int() ) node->as_array()->push_back( vi );
        return node;
      }
      case GC_type::VEC_LONG:
      {
        DEF_UNIQUE( toml::array );
        for ( auto vi : gc.get_vec_long() ) node->as_array()->push_back( vi );
        return node;
      }
      case GC_type::VEC_REAL:
      {
        DEF_UNIQUE( toml::array );
        for ( auto vi : gc.get_vec_real() ) node->as_array()->push_back( vi );
        return node;
      }
      case GC_type::VEC_COMPLEX:
      {
        toml::array data_real;
        toml::array data_imag;
        for ( auto vi : gc.get_vec_complex() )
        {
          data_real.push_back( vi.real() );
          data_imag.push_back( vi.imag() );
        }
        toml::table vec_complex;
        vec_complex.insert( "$data_real", std::move( data_real ) );
        vec_complex.insert( "$data_imag", std::move( data_imag ) );
        DEF_UNIQUE( toml::table );
        node->as_table()->insert( "$vec_complex", std::move( vec_complex ) );
        return node;
      }
      case GC_type::VEC_STRING:
      {
        DEF_UNIQUE( toml::array );
        for ( auto vi : gc.get_vec_string() ) node->as_array()->push_back( vi );
        return node;
      }
      case GC_type::VECTOR:
      {
        DEF_UNIQUE( toml::array );
        for ( auto const & vi : gc.get_vector() )
        {
          std::unique_ptr<toml::node> child{ GC_to_TOML( vi, ok ) };
          if ( child ) node->as_array()->push_back( std::move( *child ) );
          else ok = false;  // TOML has no null and skipping an element would shift the indices
        }
        return node;
      }
      case GC_type::MAP:
      {
        DEF_UNIQUE( toml::table );
        for ( auto const & im : gc.get_map() )
        {
          // TOML has no null: NOTYPE map values are skipped (the key is absent)
          std::unique_ptr<toml::node> child{ GC_to_TOML( im.second, ok ) };
          if ( child ) node->as_table()->insert( im.first, std::move( *child ) );
        }
        return node;
      }
      case GC_type::MAT_INTEGER:
      {
        mat_int_type const & M{ gc.get_mat_int() };
        toml::array          data;
        for ( auto v : M ) data.push_back( v );
        toml::table mat_int;
        mat_int.insert( "$nrows", static_cast<int64_t>( gc.num_rows() ) );
        mat_int.insert( "$ncols", static_cast<int64_t>( gc.num_cols() ) );
        mat_int.insert( "$data", data );
        DEF_UNIQUE( toml::table );
        node->as_table()->insert( "$mat_integer", std::move( mat_int ) );
        return node;
      }
      case GC_type::MAT_LONG:
      {
        mat_long_type const & M{ gc.get_mat_long() };
        toml::array           data;
        for ( auto v : M ) data.push_back( v );
        toml::table mat_long;
        mat_long.insert( "$nrows", static_cast<int64_t>( gc.num_rows() ) );
        mat_long.insert( "$ncols", static_cast<int64_t>( gc.num_cols() ) );
        mat_long.insert( "$data", data );
        DEF_UNIQUE( toml::table );
        node->as_table()->insert( "$mat_long", std::move( mat_long ) );
        return node;
      }
      case GC_type::MAT_REAL:
      {
        mat_real_type const & M{ gc.get_mat_real() };
        toml::array           data;
        for ( auto v : M ) data.push_back( v );
        toml::table mat_real;
        mat_real.insert( "$nrows", static_cast<int64_t>( gc.num_rows() ) );
        mat_real.insert( "$ncols", static_cast<int64_t>( gc.num_cols() ) );
        mat_real.insert( "$data", data );
        DEF_UNIQUE( toml::table );
        node->as_table()->insert( "$mat_real", std::move( mat_real ) );
        return node;
      }
      case GC_type::MAT_COMPLEX:
      {
        mat_complex_type const & M{ gc.get_mat_complex() };
        toml::array              data_real;
        toml::array              data_imag;
        for ( auto v : M ) data_real.push_back( v.real() );
        for ( auto v : M ) data_imag.push_back( v.imag() );
        toml::table mat_complex;
        mat_complex.insert( "$nrows", static_cast<int64_t>( gc.num_rows() ) );
        mat_complex.insert( "$ncols", static_cast<int64_t>( gc.num_cols() ) );
        mat_complex.insert( "$data_real", data_real );
        mat_complex.insert( "$data_imag", data_imag );
        DEF_UNIQUE( toml::table );
        node->as_table()->insert( "$mat_complex", std::move( mat_complex ) );
        return node;
      }
      case GC_type::POINTER:
      {
        std::ostringstream ostr;
        ostr << std::hex << gc.get_pointer<void *>();
        return NEW_UNIQUE( toml::value<std::string>, ostr.str() );
      }
      case GC_type::VEC_POINTER:
      {
        DEF_UNIQUE( toml::array );
        for ( auto vi : gc.get_vec_pointer() )
        {
          std::ostringstream ostr;
          ostr << std::hex << static_cast<void *>( vi );
          node->as_array()->push_back( ostr.str() );
        }
        return node;
      }
    }
    return empty;
  }

  //! Writes the container as a TOML document, replacing nothing on failure: the
  //! document is built in a local buffer and copied to `stream` only on success.
  //! Returns false (nothing written) when the container has no TOML representation:
  //!  - the root is not a MAP (a TOML document is a table; an empty NOTYPE root
  //!    is written as the empty document);
  //!  - an empty (NOTYPE) value is an element of a VECTOR (TOML has no null).
  //! NOTYPE map values are omitted. Strings are written on a single line
  //! (multi-line strings are disabled: they do not round-trip).
  bool GenericContainer::to_toml( ostream_type & stream ) const
  {
    bool ok{ true };
    try
    {
      if ( get_type() == GC_type::NOTYPE ) return true;
      if ( get_type() != GC_type::MAP )
      {
        std::cerr << "GenericContainer::to_toml: the root must be a map\n";
        return false;
      }
      std::unique_ptr<toml::node> root{ GC_to_TOML( *this, ok ) };
      if ( !ok )
      {
        std::cerr << "GenericContainer::to_toml: an empty value inside a vector cannot be represented in TOML\n";
        return false;
      }
      std::ostringstream buffer;
      if ( root )
      {
        auto const flags{ toml::toml_formatter::default_flags & ~toml::format_flags::allow_multi_line_strings };
        buffer << toml::toml_formatter( *root, flags );
      }
      stream << buffer.str();
    }
    catch ( std::exception const & e )
    {
      std::cerr << "GenericContainer::to_toml: " << e.what() << '\n';
      ok = false;
    }
    catch ( ... )
    {
      std::cerr << "GenericContainer::to_toml: failed\n";
      ok = false;
    }
    return ok;
  }
}  // namespace GC_namespace

//
// eof: to_toml.cc
//
