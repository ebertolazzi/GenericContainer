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
// file: from_toml.cc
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

#include "GenericContainer/GenericContainerInterface_toml.hh"

#include <iterator>
#include <sstream>
#include <fstream>
#include <string>
#include <complex>
#include <cstdint>
#include <regex>
#include <limits>
#include <cstdlib>
#include <string_view>
#include <vector>

#include "toml++/toml.hpp"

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

  /*
  //
  //    __                        _                  _
  //   / _|_ __ ___  _ __ ___    | |_ ___  _ __ ___ | |
  //  | |_| '__/ _ \| '_ ` _ \   | __/ _ \| '_ ` _ \| |
  //  |  _| | | (_) | | | | | |  | || (_) | | | | | | |
  //  |_| |_|  \___/|_| |_| |_|___\__\___/|_| |_| |_|_|
  //                         |_____|
  */

  static bool fits_int32( std::int64_t const v )
  {
    return v >= numeric_limits<int32_t>::min() && v <= numeric_limits<int32_t>::max();
  }

  // The array stored under key, or nullptr if missing / not an array.
  static toml::array const * get_array( toml::table const & t, std::string_view const key )
  {
    toml::node const * n{ t.get( key ) };
    return n != nullptr ? n->as_array() : nullptr;
  }

  static bool get_dim( toml::table const & t, std::string_view const key, std::size_t & dim )
  {
    toml::node const * n{ t.get( key ) };
    if ( n == nullptr || !n->is_integer() ) return false;
    std::int64_t const v{ n->as_integer()->get() };
    if ( v < 0 ) return false;
    dim = static_cast<std::size_t>( v );
    return true;
  }

  static bool array_to_reals( toml::array const & a, std::vector<double> & out )
  {
    out.clear();
    out.reserve( a.size() );
    for ( auto const & v : a )
    {
      if ( v.is_floating_point() ) out.push_back( v.as_floating_point()->get() );
      else if ( v.is_integer() ) out.push_back( static_cast<double>( v.as_integer()->get() ) );
      else return false;
    }
    return true;
  }

  // Decoder of the tables written by to_toml for matrices:
  //   { "$mat_integer"|"$mat_long"|"$mat_real" = { $nrows, $ncols, $data } }
  //   { "$mat_complex" = { $nrows, $ncols, $data_real, $data_imag } }
  // data are stored in the matrix storage order (column-major).
  // Returns false (leaving gc untouched) if the table is not a well formed matrix table.
  static bool TOML_to_matrix( toml::table const & tbl, GenericContainer & gc )
  {
    if ( tbl.size() != 1 ) return false;
    auto const it{ tbl.begin() };
    std::string_view const tag{ it->first.str() };
    toml::table const *    m{ it->second.as_table() };
    if ( m == nullptr ) return false;
    std::size_t nr{ 0 }, nc{ 0 };
    if ( !get_dim( *m, "$nrows", nr ) || !get_dim( *m, "$ncols", nc ) ) return false;
    if ( m->size() != ( tag == "$mat_complex" ? 4u : 3u ) ) return false;
    if ( nc != 0 && nr > numeric_limits<std::size_t>::max() / nc ) return false;
    std::size_t const N{ nr * nc };

    if ( tag == "$mat_integer" || tag == "$mat_long" )
    {
      toml::array const * a{ get_array( *m, "$data" ) };
      if ( a == nullptr || a->size() != N ) return false;
      std::vector<std::int64_t> data;
      data.reserve( N );
      for ( auto const & v : *a )
      {
        if ( !v.is_integer() ) return false;
        data.push_back( v.as_integer()->get() );
      }
      if ( tag == "$mat_integer" )
      {
        for ( auto const v : data )
          if ( !fits_int32( v ) ) return false;
        GC::mat_int_type & M{ gc.set_mat_int( nr, nc ) };
        for ( std::size_t i{ 0 }; i < N; ++i ) M[i] = static_cast<std::int32_t>( data[i] );
      }
      else
      {
        GC::mat_long_type & M{ gc.set_mat_long( nr, nc ) };
        for ( std::size_t i{ 0 }; i < N; ++i ) M[i] = data[i];
      }
      return true;
    }
    if ( tag == "$mat_real" )
    {
      toml::array const *   a{ get_array( *m, "$data" ) };
      std::vector<double> data;
      if ( a == nullptr || a->size() != N || !array_to_reals( *a, data ) ) return false;
      GC::mat_real_type & M{ gc.set_mat_real( nr, nc ) };
      for ( std::size_t i{ 0 }; i < N; ++i ) M[i] = data[i];
      return true;
    }
    if ( tag == "$mat_complex" )
    {
      toml::array const * ar{ get_array( *m, "$data_real" ) };
      toml::array const * ai{ get_array( *m, "$data_imag" ) };
      std::vector<double> re, im;
      if ( ar == nullptr || ai == nullptr || ar->size() != N || ai->size() != N ) return false;
      if ( !array_to_reals( *ar, re ) || !array_to_reals( *ai, im ) ) return false;
      GC::mat_complex_type & M{ gc.set_mat_complex( nr, nc ) };
      for ( std::size_t i{ 0 }; i < N; ++i ) M[i] = GC::complex_type( re[i], im[i] );
      return true;
    }
    return false;
  }

  // Decoder of the tag tables written by to_toml for complex values:
  //   { "$complex" = [ re, im ] }
  //   { "$vec_complex" = { "$data_real" = [ ... ], "$data_imag" = [ ... ] } }
  // Returns false (leaving gc untouched) if the table is not a well formed complex table.
  static bool TOML_to_complex( toml::table const & tbl, GenericContainer & gc )
  {
    if ( tbl.size() != 1 ) return false;
    auto const         it{ tbl.begin() };
    std::string_view const tag{ it->first.str() };
    if ( tag == "$complex" )
    {
      toml::array const * a{ it->second.as_array() };
      std::vector<double> ri;
      if ( a == nullptr || a->size() != 2 || !array_to_reals( *a, ri ) ) return false;
      gc.set_complex( ri[0], ri[1] );
      return true;
    }
    if ( tag == "$vec_complex" )
    {
      toml::table const * m{ it->second.as_table() };
      if ( m == nullptr || m->size() != 2 ) return false;
      toml::array const * ar{ get_array( *m, "$data_real" ) };
      toml::array const * ai{ get_array( *m, "$data_imag" ) };
      std::vector<double> re, im;
      if ( ar == nullptr || ai == nullptr || ar->size() != ai->size() ) return false;
      if ( !array_to_reals( *ar, re ) || !array_to_reals( *ai, im ) ) return false;
      GC::vec_complex_type & V{ gc.set_vec_complex() };
      V.reserve( re.size() );
      for ( std::size_t i{ 0 }; i < re.size(); ++i ) V.emplace_back( re[i], im[i] );
      return true;
    }
    return false;
  }

  //! Maximum nesting depth accepted by from_toml (same limit as the YAML bridge): the
  //! conversion recurses once per level, whatever the limits of the TOML parser are.
  static constexpr std::size_t toml_max_depth = 512;

  static bool TOML_to_GC( toml::node const & node, GenericContainer & gc, std::size_t const depth )
  {
    if ( depth > toml_max_depth )
    {
      std::cerr << "GenericContainer::from_toml: document nested deeper than " << toml_max_depth << " levels\n";
      return false;
    }
    bool ok{ true };

    if ( node.is_string() ) { gc.set_string( node.as_string()->get() ); }
    else if ( node.is_integer() )
    {
      std::int64_t tmp{ node.as_integer()->get() };
      if ( fits_int32( tmp ) )
      {
        gc.set_int( std::int32_t( tmp ) );
      }
      else
      {
        gc.set_long( tmp );
      }
    }
    else if ( node.is_floating_point() ) { gc.set_real( node.as_floating_point()->get() ); }
    else if ( node.is_boolean() ) { gc.set_bool( node.as_boolean()->get() ); }
    else if ( node.is_date() )
    {
      std::ostringstream oss;
      oss << node.as_date()->get();
      gc["$date"] = oss.str();
    }
    else if ( node.is_time() )
    {
      std::ostringstream oss;
      oss << node.as_time()->get();
      gc["$time"] = oss.str();
    }
    else if ( node.is_date_time() )
    {
      std::ostringstream oss;
      oss << node.as_date_time()->get();
      gc["$date_time"] = oss.str();
    }
    else if ( node.is_table() && ( TOML_to_matrix( *node.as_table(), gc ) || TOML_to_complex( *node.as_table(), gc ) ) )
    {
      // matrix / complex tag table written by to_toml: gc already set
    }
    else if ( node.is_table() )
    {
      GC::map_type & gc_map{ gc.set_map() };
      for ( const auto & [key, value] : *node.as_table() )
      {
        GenericContainer & gc1{ gc_map[std::string( key.str() )] };
        ok = TOML_to_GC( value, gc1, depth + 1 );
        if ( !ok ) break;
      }
    }
    else if ( node.is_array_of_tables() )
    {
      gc.set_vector();
      std::size_t i{ 0 };
      for ( const auto & value : *node.as_array() )
      {
        ok = TOML_to_GC( value, gc[i++], depth + 1 );
        if ( !ok ) break;
      }
    }
    else if ( node.is_array() )
    {
      auto ary = node.as_array();

      bool is_string_array{ true };
      bool is_integer_array{ true };
      bool is_float_array{ true };
      for ( const auto & value : *ary )
      {
        if ( !value.is_string() ) is_string_array = false;
        if ( !value.is_integer() ) is_integer_array = false;
        if ( !value.is_floating_point() ) is_float_array = false;
      }
      size_t N{ ary->size() };
      if ( N == 0 )
      {
        // no element to infer the type from: an empty array is an empty (generic) VECTOR,
        // not an empty VEC_STRING (so an empty VEC_REAL/VEC_INT/... written by to_toml
        // reads back as an empty VECTOR)
        gc.set_vector( 0 );
      }
      else if ( is_string_array )
      {
        GC::vec_string_type & V{ gc.set_vec_string() };
        V.reserve( N );
        for ( const auto & value : *ary ) V.emplace_back( value.as_string()->get() );
      }
      else if ( is_integer_array )
      {
        bool all_int32{ true };
        for ( const auto & value : *ary )
          if ( !fits_int32( value.as_integer()->get() ) ) all_int32 = false;
        if ( all_int32 )
        {
          GC::vec_int_type & V{ gc.set_vec_int() };
          V.reserve( N );
          for ( const auto & value : *ary ) V.emplace_back( static_cast<std::int32_t>( value.as_integer()->get() ) );
        }
        else
        {
          GC::vec_long_type & V{ gc.set_vec_long() };
          V.reserve( N );
          for ( const auto & value : *ary ) V.emplace_back( value.as_integer()->get() );
        }
      }
      else if ( is_float_array )
      {
        GC::vec_real_type & V{ gc.set_vec_real() };
        V.reserve( N );
        for ( const auto & value : *ary ) V.emplace_back( value.as_floating_point()->get() );
      }
      else
      {
        gc.set_vector();
        std::size_t i{ 0 };
        for ( const auto & value : *ary )
        {
          ok = TOML_to_GC( value, gc[i++], depth + 1 );
          if ( !ok ) break;
        }
      }
    }
    else
    {
      gc.clear();
      ok = false;
    }
    return ok;
  }

  bool GenericContainer::from_toml( istream_type & stream )
  {
    bool ok{ true };
    try
    {
      // The document replaces the content (like from_json): it is converted into
      // a local container, moved into *this only on success, so on failure *this
      // is left untouched.
      GenericContainer tmp;
      ok = TOML_to_GC( toml::parse( stream ), tmp, 0 );
      if ( ok )
      {
        tmp.collapse();
        *this = std::move( tmp );
      }
    }
    catch ( std::exception const & e )
    {
      std::cerr << "GenericContainer::from_toml: " << e.what() << '\n';
      ok = false;
    }
    catch ( ... )
    {
      std::cerr << "GenericContainer::from_toml: failed\n";
      ok = false;
    }
    return ok;
  }

}  // namespace GC_namespace

//
// eof: from_toml.cc
//
