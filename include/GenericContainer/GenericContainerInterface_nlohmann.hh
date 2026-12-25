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

#pragma once

#ifndef GENERIC_CONTAINER_INTERFACE_NLOHMANN_HH
#define GENERIC_CONTAINER_INTERFACE_NLOHMANN_HH

#include "GenericContainer.hh"

#include <nlohmann/json.hpp>

#include <cmath>
#include <cstdint>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>

//!
//! Opt-in `nlohmann::json` support for `GenericContainer`.
//!
//! Including this header (and only this header) enables conversion between
//! `GC_namespace::GenericContainer` and `nlohmann::json` via the standard
//! `adl_serializer` customization point:
//!
//! \code
//! GC_namespace::GenericContainer gc; gc["a"] = 42;
//! nlohmann::json j = gc;                                            // to_json
//! GC_namespace::GenericContainer gc2 = j.get<GC_namespace::GenericContainer>(); // from_json
//! \endcode
//!
//! `nlohmann::json` is header-only, and so is this adapter: `GenericContainer`
//! itself has no hard dependency on it, only translation units that include
//! this header need `nlohmann/json.hpp` on their include path.
//!
//! \par Encodings that have no native JSON type
//! JSON has neither complex numbers, NaN/Inf nor empty matrices of a given
//! shape. Instead of writing them lossily (`null`, strings, empty arrays) they
//! use single-key tag objects, the same `$`-tag convention of the YAML/TOML
//! bridges, and `from_json` decodes them back:
//!
//! | GenericContainer value            | JSON                                              |
//! |-----------------------------------|---------------------------------------------------|
//! | COMPLEX `re + i im`               | `{"$complex": [re, im]}`                          |
//! | VEC_COMPLEX / MAT_COMPLEX         | array / array of columns of `{"$complex": ...}`   |
//! | REAL NaN, +Inf, -Inf              | `{"$real": "nan"}`, `{"$real": "inf"}`, `{"$real": "-inf"}` |
//! | non finite part of a complex      | the string `"nan"`, `"inf"`, `"-inf"` inside `$complex` |
//! | matrix with 0 rows or 0 columns   | `{"$mat_integer"|"$mat_long"|"$mat_real"|"$mat_complex": [nrows, ncols]}` |
//!
//! Finite reals are written with the shortest representation that reads back
//! to the same double (the sign of `-0.0` is kept). A NaN reads back as a NaN
//! (its sign and payload are not preserved). A malformed tag object (wrong
//! arity or types) is not an error: it is read as an ordinary map. A GC map
//! that happens to consist of exactly one of these tag keys is therefore read
//! back as the tagged value.
//!
//! \par Integer types
//! JSON has a single integer type: integers that fit in 32 bits are read as INTEGER, the
//! others as LONG. A LONG / VEC_LONG / MAT_LONG whose values all fit in 32 bits therefore
//! comes back as INTEGER / VEC_INTEGER / MAT_INTEGER (the same holds for the YAML and TOML
//! bridges); the numeric values are preserved.
//!
//! \par Limits
//! `from_json` rejects documents nested deeper than `max_nesting_depth` (512)
//! levels by throwing `std::runtime_error` (the member
//! `GenericContainer::from_json` turns it into a `false` return value), so
//! that hostile input cannot overflow the stack. Integers outside the signed
//! 64-bit range are rejected with `std::out_of_range`.
//!
//! \par Strings
//! `GenericContainer::to_json` serializes invalid UTF-8 with the nlohmann
//! `error_handler_t::replace` policy: every invalid byte sequence is replaced
//! by U+FFFD (this is lossy but never throws). A plain `nlohmann::json j = gc;`
//! stores the raw bytes unchanged; calling `j.dump()` on it throws
//! `nlohmann::json::type_error` 316 for invalid UTF-8 unless an error handler
//! is passed to `dump`.
//!
namespace nlohmann
{

  //!
  //! \addtogroup JSON
  //!
  //! @{

  //!
  //! \brief `nlohmann::adl_serializer` specialization for `GenericContainer`.
  //!
  //! It lets `nlohmann::json j = gc;` and `j.get<GenericContainer>()` convert
  //! between a `GenericContainer` and a `nlohmann::json` value (see the notes
  //! above for the mapping of non finite reals, complex numbers, pointers and
  //! matrices).
  //!
  template <>
  struct adl_serializer<GC_namespace::GenericContainer>
  {
    //! Shorthand for `GC_namespace::GenericContainer`.
    using GenericContainer = GC_namespace::GenericContainer;
    //! Shorthand for `GC_namespace::GC_type`.
    using GC_type          = GC_namespace::GC_type;

    //! Maximum nesting depth accepted by `from_json` (same limit as the YAML bridge).
    static constexpr std::size_t max_nesting_depth{ 512 };

    //!
    //! \brief Convert a `GenericContainer` to a `nlohmann::json` value.
    //!
    //! \param[out] j  JSON value receiving the result.
    //! \param[in]  gc Container to convert.
    //!
    static void
    to_json( json & j, GenericContainer const & gc )
    {
      switch ( gc.get_type() )
      {
        case GC_type::NOTYPE: j = nullptr; break;
        case GC_type::BOOL: j = gc.get_bool(); break;
        case GC_type::INTEGER: j = gc.get_int(); break;
        case GC_type::LONG: j = gc.get_long(); break;
        case GC_type::REAL: j = real_to_json( gc.get_real() ); break;
        case GC_type::COMPLEX: j = complex_to_json( gc.get_complex() ); break;
        case GC_type::STRING: j = gc.get_string(); break;
        case GC_type::POINTER: j = pointer_to_hex( gc.get_pvoid() ); break;
        case GC_type::VEC_BOOL: j = gc.get_vec_bool(); break;
        case GC_type::VEC_INTEGER: j = gc.get_vec_int(); break;
        case GC_type::VEC_LONG: j = gc.get_vec_long(); break;
        case GC_type::VEC_REAL:
        {
          json arr = json::array();
          for ( auto const vi : gc.get_vec_real() ) arr.push_back( real_to_json( vi ) );
          j = std::move( arr );
          break;
        }
        case GC_type::VEC_STRING: j = gc.get_vec_string(); break;
        case GC_type::VEC_COMPLEX:
        {
          json arr = json::array();
          for ( auto const & vi : gc.get_vec_complex() ) arr.push_back( complex_to_json( vi ) );
          j = std::move( arr );
          break;
        }
        case GC_type::VEC_POINTER:
        {
          json arr = json::array();
          for ( auto const & vi : gc.get_vec_pointer() ) arr.push_back( pointer_to_hex( vi ) );
          j = std::move( arr );
          break;
        }
        case GC_type::VECTOR:
        {
          json arr = json::array();
          for ( auto const & vi : gc.get_vector() )
          {
            json jj;
            to_json( jj, vi );
            arr.push_back( std::move( jj ) );
          }
          j = std::move( arr );
          break;
        }
        case GC_type::MAP:
        {
          json obj = json::object();
          for ( auto const & [key, val] : gc.get_map() )
          {
            json jj;
            to_json( jj, val );
            obj[key] = std::move( jj );
          }
          j = std::move( obj );
          break;
        }
        case GC_type::MAT_INTEGER: j = matrix_to_json( gc.get_mat_int(), "$mat_integer" ); break;
        case GC_type::MAT_LONG: j = matrix_to_json( gc.get_mat_long(), "$mat_long" ); break;
        case GC_type::MAT_REAL: j = matrix_to_json( gc.get_mat_real(), "$mat_real" ); break;
        case GC_type::MAT_COMPLEX: j = matrix_to_json( gc.get_mat_complex(), "$mat_complex" ); break;
      }
    }

    //!
    //! \brief Convert a `nlohmann::json` value to a `GenericContainer`.
    //!
    //! The container is cleared first and the result is collapsed (homogeneous
    //! arrays become typed vectors or matrices). Nesting deeper than
    //! `max_nesting_depth` is rejected.
    //!
    //! \param[in]  j  JSON value to convert.
    //! \param[out] gc Container receiving the result.
    //!
    static void
    from_json( json const & j, GenericContainer & gc )
    {
      gc.clear();
      from_json_value( j, gc, 0 );
      // Collapse homogeneous vectors of scalars (and, when possible, vectors of
      // matching-length vectors) into vec_int_type/vec_real_type/... and matrices,
      // mirroring GenericContainer::from_json()'s own JSON path. Without this, an
      // array like [1,2,3] would decode into a generic vector<GenericContainer> of
      // three INTEGER-typed elements, forcing callers such as copyto_vec_real() to
      // promote element-by-element instead of getting the fast, expected
      // vec_real_type/vec_int_type representation directly.
      gc.collapse();
    }

  private:
    //! Finite reals are plain JSON numbers; NaN/Inf, which JSON cannot represent
    //! (nlohmann would silently write `null`), are the tag object `{"$real": "nan"|"inf"|"-inf"}`.
    static json
    real_to_json( double const x )
    {
      if ( std::isfinite( x ) ) return json( x );
      return json{ { "$real", non_finite_text( x ) } };
    }

    static char const *
    non_finite_text( double const x )
    {
      if ( std::isnan( x ) ) return "nan";
      return x < 0 ? "-inf" : "inf";
    }

    //! A part of a complex: a number, or the string "nan"/"inf"/"-inf".
    static json
    part_to_json( double const x )
    {
      if ( std::isfinite( x ) ) return json( x );
      return json( non_finite_text( x ) );
    }

    static json
    complex_to_json( GC_namespace::complex_type const & z )
    {
      return json{ { "$complex", json::array( { part_to_json( z.real() ), part_to_json( z.imag() ) } ) } };
    }

    static json
    element_to_json( std::int32_t const v ) { return json( v ); }
    static json
    element_to_json( std::int64_t const v ) { return json( v ); }
    static json
    element_to_json( double const v ) { return real_to_json( v ); }
    static json
    element_to_json( GC_namespace::complex_type const & v ) { return complex_to_json( v ); }

    //! Array of columns; a matrix with no entry (0 rows or 0 columns) cannot be
    //! told apart from an empty vector (or from another shape) by an array, so it
    //! is written as `{tag: [nrows, ncols]}`.
    template <typename Mat>
    static json
    matrix_to_json( Mat const & M, char const * const tag )
    {
      std::size_t const NR{ M.num_rows() };
      std::size_t const NC{ M.num_cols() };
      if ( NR == 0 || NC == 0 ) return json{ { tag, json::array( { NR, NC } ) } };
      json arr = json::array();
      for ( std::size_t jc{ 0 }; jc < NC; ++jc )
      {
        json col = json::array();
        for ( std::size_t ir{ 0 }; ir < NR; ++ir ) col.push_back( element_to_json( M( ir, jc ) ) );
        arr.push_back( std::move( col ) );
      }
      return arr;
    }

    static std::string
    pointer_to_hex( void const * p )
    {
      std::ostringstream ss;
      ss << std::hex << std::showbase << reinterpret_cast<std::uintptr_t>( p );
      return ss.str();
    }

    //! Decoder of a real: a JSON number, or "nan"/"inf"/"-inf".
    static bool
    json_to_part( json const & v, double & x )
    {
      if ( v.is_number() ) { x = v.get<double>(); return true; }
      if ( !v.is_string() ) return false;
      auto const & s{ v.get_ref<std::string const &>() };
      if ( s == "nan" ) x = std::numeric_limits<double>::quiet_NaN();
      else if ( s == "inf" ) x = std::numeric_limits<double>::infinity();
      else if ( s == "-inf" ) x = -std::numeric_limits<double>::infinity();
      else return false;
      return true;
    }

    //! Decoder of the tag objects written by `to_json` (see the file documentation).
    //! Returns false, leaving `gc` untouched, if `j` is not a well formed tag object.
    static bool
    tag_to_value( json const & j, GenericContainer & gc )
    {
      if ( j.size() != 1 ) return false;
      auto const &     key{ j.begin().key() };
      json const &     val{ j.begin().value() };
      if ( key == "$complex" )
      {
        double part[2];
        if ( !val.is_array() || val.size() != 2 || !json_to_part( val[0], part[0] ) || !json_to_part( val[1], part[1] ) )
          return false;
        gc.set_complex( part[0], part[1] );
        return true;
      }
      if ( key == "$real" )
      {
        if ( !val.is_string() ) return false;
        double x;
        if ( !json_to_part( val, x ) ) return false;
        gc.set_real( x );
        return true;
      }
      if ( key == "$mat_integer" || key == "$mat_long" || key == "$mat_real" || key == "$mat_complex" )
      {
        if ( !val.is_array() || val.size() != 2 || !val[0].is_number_unsigned() || !val[1].is_number_unsigned() )
          return false;
        auto const nr{ val[0].get<std::uint64_t>() };
        auto const nc{ val[1].get<std::uint64_t>() };
        // only the shapes that an array of columns cannot carry (no entry at all);
        // this also keeps hostile dimensions from allocating anything
        constexpr std::uint64_t dim_max{ std::numeric_limits<std::uint32_t>::max() };
        if ( ( nr != 0 && nc != 0 ) || nr > dim_max || nc > dim_max ) return false;
        if ( key == "$mat_integer" ) gc.set_mat_int( static_cast<std::size_t>( nr ), static_cast<std::size_t>( nc ) );
        else if ( key == "$mat_long" ) gc.set_mat_long( static_cast<std::size_t>( nr ), static_cast<std::size_t>( nc ) );
        else if ( key == "$mat_real" ) gc.set_mat_real( static_cast<std::size_t>( nr ), static_cast<std::size_t>( nc ) );
        else gc.set_mat_complex( static_cast<std::size_t>( nr ), static_cast<std::size_t>( nc ) );
        return true;
      }
      return false;
    }

    static void
    from_json_value( json const & j, GenericContainer & gc, std::size_t const depth )
    {
      if ( depth > max_nesting_depth )
        throw std::runtime_error( "GenericContainer from_json: nesting deeper than " + std::to_string( max_nesting_depth ) +
                                  " levels" );
      if ( j.is_null() ) { gc.clear(); }
      else if ( j.is_boolean() ) { gc = j.get<bool>(); }
      else if ( j.is_number_integer() )
      {
        // nlohmann stores every non-negative integer literal as unsigned, so the
        // representation must be chosen by value (signed ranges), never by the
        // unsigned type: values in (INT32_MAX, UINT32_MAX] must not wrap.
        using int_type  = GenericContainer::int_type;
        using long_type = GenericContainer::long_type;
        if ( j.is_number_unsigned() )
        {
          auto const v{ j.get<std::uint64_t>() };
          if ( v <= static_cast<std::uint64_t>( std::numeric_limits<int_type>::max() ) )
            gc.set_int( static_cast<int_type>( v ) );
          else if ( v <= static_cast<std::uint64_t>( std::numeric_limits<long_type>::max() ) )
            gc.set_long( static_cast<long_type>( v ) );
          else
            // No signed type can hold it and a real would silently lose digits.
            throw std::out_of_range( "GenericContainer from_json: integer " + std::to_string( v ) +
                                     " exceeds the 64-bit signed range" );
        }
        else
        {
          auto const v{ j.get<std::int64_t>() };
          if ( v >= static_cast<std::int64_t>( std::numeric_limits<int_type>::min() ) &&
               v <= static_cast<std::int64_t>( std::numeric_limits<int_type>::max() ) )
            gc.set_int( static_cast<int_type>( v ) );
          else
            gc.set_long( static_cast<long_type>( v ) );
        }
      }
      else if ( j.is_number_float() ) { gc = j.get<GenericContainer::real_type>(); }
      else if ( j.is_string() ) { gc = j.get<std::string>(); }
      else if ( j.is_array() )
      {
        auto & V{ gc.set_vector( j.size() ) };
        for ( std::size_t i{ 0 }; i < j.size(); ++i ) from_json_value( j[i], V[i], depth + 1 );
      }
      else if ( j.is_object() )
      {
        if ( tag_to_value( j, gc ) ) return;
        auto & M{ gc.set_map() };
        for ( auto it{ j.begin() }; it != j.end(); ++it ) from_json_value( it.value(), M[it.key()], depth + 1 );
      }
    }
  };

  //!
  //! @}
  //!

}  // namespace nlohmann

#endif

//
// eof: GenericContainerInterface_nlohmann.hh
//
