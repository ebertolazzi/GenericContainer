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
// file: GenericContainerCinterface.cc
//

#ifndef DOXYGEN_SHOULD_SKIP_THIS

#ifdef _MSC_VER
#pragma warning( disable : 4661 )
#endif

/*
 \file GenericContainerCinterface.cc
 This file contains the sources for the C interface to `GenericContainer`
 */

#include "GenericContainer/GenericContainer.hh"
#include "GenericContainer/GenericContainerInterface_C.h"

#include <cmath>
#include <limits>
#include <memory>
#include <stdexcept>
#include <utility>

#ifdef __clang__
#pragma clang diagnostic ignored "-Wc++98-compat"
#pragma clang diagnostic ignored "-Wexit-time-destructors"
#pragma clang diagnostic ignored "-Wglobal-constructors"
#endif

#include <vector>
#include <map>
#include <string>
#include <deque>
#include <algorithm>

namespace GC_namespace
{

  // -------------------------------------------------------
  class GenericContainerExplorer
  {
    enum
    {
      GENERIC_CONTAINER_OK        = 0,
      GENERIC_CONTAINER_BAD_TYPE  = 1,
      GENERIC_CONTAINER_NO_DATA   = 2,
      GENERIC_CONTAINER_NOT_EMPTY = 3,
      GENERIC_CONTAINER_BAD_HEAD  = 4
    };

    GenericContainer          data;
    deque<GenericContainer *> head;

    // Keys of the map selected by init_map_key(), copied when the iteration starts.
    // A snapshot, not an iterator into the map: the map may be modified, replaced
    // or destroyed (pop, set_*, push_*_position) while the C caller is iterating,
    // and an iterator would then dangle.
    std::vector<string_type> map_keys;
    std::size_t              map_key_pos{ 0 };

  public:
    GenericContainerExplorer() { head.push_back( &data ); }
    ~GenericContainerExplorer() = default;

    [[nodiscard]] GenericContainer *       top();
    [[nodiscard]] GenericContainer const * top() const;

    [[nodiscard]] void *       mem_ptr() { return &data; }
    [[nodiscard]] void const * mem_ptr() const { return &data; }

    [[nodiscard]] int check( GC_type data_type ) const;
    [[nodiscard]] int check_no_data( GC_type data_type ) const;

    int pop();
    int push( GenericContainer * gc );
    int push_vector_position( unsigned pos );
    int push_map_position( char const pos[] );
    int init_map_key();

    string_view next_map_key();

    int reset();
  };

  GenericContainer * GenericContainerExplorer::top()
  {
    GC_assert( !head.empty(), "GenericContainerExplorer::top() empty stack!" );
    GC_assert( head.back() != nullptr, "GenericContainerExplorer::top() bad top pointer!" );
    return head.back();
  }

  GenericContainer const * GenericContainerExplorer::top() const
  {
    GC_assert( !head.empty(), "GenericContainerExplorer::top() empty stack!" );
    GC_assert( head.back() != nullptr, "GenericContainerExplorer::top() bad top pointer!" );
    return head.back();
  }

  int GenericContainerExplorer::check( GC_type const data_type ) const
  {
    if ( head.empty() ) return GENERIC_CONTAINER_BAD_HEAD;
    if ( head.back() == nullptr ) return GENERIC_CONTAINER_NO_DATA;
    if ( data_type == head.back()->get_type() ) return GENERIC_CONTAINER_OK;
    return GENERIC_CONTAINER_BAD_TYPE;
  }

  int GenericContainerExplorer::check_no_data( GC_type const data_type ) const
  {
    if ( head.empty() ) return GENERIC_CONTAINER_BAD_HEAD;
    if ( head.back() == nullptr ) return GENERIC_CONTAINER_NO_DATA;
    if ( GC_type::NOTYPE == head.back()->get_type() || data_type == head.back()->get_type() )
      return GENERIC_CONTAINER_OK;
    return GENERIC_CONTAINER_NOT_EMPTY;
  }

  int GenericContainerExplorer::pop()
  {
    // the root (head[0] == &data) is never popped: an empty stack would leave the
    // explorer unusable, since reset() could not bring it back
    if ( head.size() <= 1 ) return GENERIC_CONTAINER_NO_DATA;
    head.pop_back();
    return GENERIC_CONTAINER_OK;
  }

  int GenericContainerExplorer::push( GenericContainer * gc )
  {
    head.push_back( gc );
    return GENERIC_CONTAINER_OK;
  }

  int GenericContainerExplorer::push_vector_position( unsigned const pos )
  {
    int const ok{ check( GC_type::VECTOR ) };
    if ( ok == GENERIC_CONTAINER_OK )
    {
      GenericContainer * gc = &( ( *head.back() )[pos] );
      head.push_back( gc );
    }
    return ok;
  }

  int GenericContainerExplorer::push_map_position( char const pos[] )
  {
    int const ok{ check( GC_type::MAP ) };
    if ( ok == GENERIC_CONTAINER_OK )
    {
      GenericContainer * gc = &( ( *head.back() )[pos] );
      head.push_back( gc );
    }
    return ok;
  }

  int GenericContainerExplorer::init_map_key()
  {
    int const ok{ check( GC_type::MAP ) };
    if ( ok == GENERIC_CONTAINER_OK )
    {
      map_type const & m = std::as_const( *head.back() ).get_map();
      map_keys.clear();
      map_keys.reserve( m.size() );
      for ( auto const & kv : m ) map_keys.push_back( kv.first );
      map_key_pos = 0;
    }
    return ok;
  }

  string_view GenericContainerExplorer::next_map_key()
  {
    if ( map_key_pos < map_keys.size() ) return map_keys[map_key_pos++];
    return "";
  }

  int GenericContainerExplorer::reset()
  {
    if ( head.empty() ) head.push_back( &data );
    while ( head.size() > 1 ) head.pop_back();
    return GENERIC_CONTAINER_OK;
  }

}  // namespace GC_namespace

#define GC_TRY( A )                               \
  try                                             \
  {                                               \
    A;                                            \
  }                                               \
  catch ( std::exception & err )                  \
  {                                               \
    std::cerr << "Error: " << err.what() << "\n"; \
    return GENERIC_CONTAINER_NO_DATA;             \
  }                                               \
  catch ( ... )                                   \
  {                                               \
    return GENERIC_CONTAINER_NO_DATA;             \
  }

// Same convention for functions returning a value: no C++ exception may cross
// the extern "C" boundary. A is a statement list that returns; on failure the
// message goes to std::cerr (as in GC_TRY) and FAIL (a neutral value) is returned.
#define GC_TRY_RET( A, FAIL )                     \
  try                                             \
  {                                               \
    A;                                            \
  }                                               \
  catch ( std::exception & err )                  \
  {                                               \
    std::cerr << "Error: " << err.what() << "\n"; \
    return FAIL;                                  \
  }                                               \
  catch ( ... )                                   \
  {                                               \
    return FAIL;                                  \
  }

#define GC_NAN std::numeric_limits<double>::quiet_NaN()

using namespace ::GC_namespace;

// the map OWNS the explorers: erasing an entry frees it (the raw-pointer
// version leaked every GC_new/GC_delete cycle)
typedef std::map<string_type, std::unique_ptr<GenericContainerExplorer>> MAP;

static MAP                        gc_explorer;
static GenericContainerExplorer * gc_active = nullptr;

// Read-only element access for the C getters. A generic VECTOR holds one
// GenericContainer per element and is read element-wise; typed vectors go through
// the const typed accessors. Neither path promotes, converts or grows the container
// (the non-const get_*_at overloads do all of that).
// negative C indices must be rejected, not wrapped to huge unsigned values
static std::size_t c_index( int const i )
{
  if ( i < 0 ) throw std::out_of_range( "GenericContainerInterface_C: negative index" );
  return static_cast<std::size_t>( i );
}

static bool c_bool_at( GenericContainer const & c, std::size_t const i, string_view const where )
{
  return c.get_type() == GC_type::VECTOR ? c( i, where ).get_bool( where ) : c.get_bool_at( i, where );
}

static int_type c_int_at( GenericContainer const & c, std::size_t const i, string_view const where )
{
  return c.get_type() == GC_type::VECTOR ? c( i, where ).get_int( where ) : c.get_int_at( i, where );
}

static string_type const & c_string_at( GenericContainer const & c, std::size_t const i, string_view const where )
{
  return c.get_type() == GC_type::VECTOR ? c( i, where ).get_string( where ) : c.get_string_at( i, where );
}

extern "C"
{
  int GC_new( char const id[] )
  {
    if ( id == nullptr ) return GENERIC_CONTAINER_NO_DATA;
    GC_TRY(
      // ckeck if exists
      auto pos = gc_explorer.find( id );
      if ( pos == gc_explorer.end() )
        pos = gc_explorer.emplace( id, std::make_unique<GenericContainerExplorer>() ).first;
      gc_active = pos->second.get() );
    return GENERIC_CONTAINER_OK;
  }

  int GC_select( char const id[] )
  {
    if ( id == nullptr ) return GENERIC_CONTAINER_NO_DATA;
    GC_TRY(
      // ckeck if exists
      auto pos{ gc_explorer.find( id ) };
      if ( pos == gc_explorer.end() )
        pos = gc_explorer.emplace( id, std::make_unique<GenericContainerExplorer>() ).first;
      gc_active = pos->second.get() );
    return GENERIC_CONTAINER_OK;
  }

  void * GC_mem_ptr( char const id[] )
  {
    if ( GC_select( id ) != GENERIC_CONTAINER_OK ) return nullptr;
    if ( gc_active == nullptr ) return nullptr;
    return gc_active->mem_ptr();
  }

  int GC_delete( char const id[] )
  {
    if ( id == nullptr ) return GENERIC_CONTAINER_NO_DATA;
    GC_TRY(
      // do not leave the active pointer dangling when its container goes away
      if ( auto pos{ gc_explorer.find( id ) }; pos != gc_explorer.end() )
      {
        if ( gc_active == pos->second.get() ) gc_active = nullptr;
        gc_explorer.erase( pos );
      } );
    return GENERIC_CONTAINER_OK;
  }

  int GC_fill_for_test( char const id[] )
  {
    // ckeck if exists
    if ( GC_select( id ) != GENERIC_CONTAINER_OK || gc_active == nullptr ) return GENERIC_CONTAINER_NO_DATA;
    try
    {
    GenericContainer & gc = *static_cast<GenericContainer *>( gc_active->mem_ptr() );
  
      vector_type & v = gc.set_vector();
      v.resize( 11 );
      v[0] = 1;
      v[1].set_vec_real();
      v[2].set_map();
      v[3].set_vec_string();
      v[4] = 1.3;
      v[5] = "pippo";
      v[6].set_map();
      v[7].set_vector();
      v[10]              = true;
      vec_real_type & vv = v[1].get_vec_real();
      vv.resize( 10 );
      vv[2]                  = 123;
      map_type & mm          = v[2].get_map();
      mm["pippo"]            = 13;
      mm["pluto"]            = 1;
      mm["paperino"]         = 3;
      GenericContainer & gmm = v[2];        // access element 2 as GenericContainer
      gmm["aaa"]             = "stringa1";  // is the same as mm["aaa"] = "stringa"
      gmm["bbb"]             = "stringa2";  // is the same as mm["aaa"] = "stringa"
      vec_string_type & vs   = v[3].get_vec_string();
      vs.emplace_back( "string1" );
      vs.emplace_back( "string2" );
      vs.emplace_back( "string3" );
      vs.emplace_back( "string4" );
      map_type & m = v[6].get_map();
      m["aaa"]     = 123;
      m["bbb"]     = 3.4;
      m["vector"].set_vec_int();
      vec_int_type & vi = m["vector"].get_vec_int();
      vi.push_back( 12 );
      vi.push_back( 10 );
      vi.push_back( 1 );
  
      vector_type & vg = v[7].get_vector();
      vg.resize( 4 );
      vg[0]                  = 123;
      vg[1]                  = 3.14;
      vg[2]                  = "nonna papera";
      vec_complex_type & vg1 = vg[3].set_vec_complex();
      vg1.emplace_back( 1 );
      vg1.emplace_back( 2 );
      vg1.emplace_back( 3 );
      vg1.emplace_back( -12, 2 );
  
      GenericContainer & gm = v[8];
      gm.set_mat_real( 2, 2 );
      gm.get_real_at( 1, 1 ) = 2;
      gm.get_real_at( 0, 1 ) = 3;
  
      GenericContainer & gm1 = v[9];
      gm1.set_mat_complex( 2, 2 );
      gm1.get_complex_at( 1, 1 ) = std::complex<double>( 2, 2 );
      gm1.get_complex_at( 0, 1 ) = std::complex<double>( 1, -1 );
  
    }
    catch ( std::exception & err )
    {
      std::cerr << "Error: " << err.what() << "\n";
      return GENERIC_CONTAINER_NO_DATA;
    }
    catch ( ... )
    {
      return GENERIC_CONTAINER_NO_DATA;
    }
    return GENERIC_CONTAINER_OK;
  }

  int GC_pop_head()
  {
    if ( gc_active == nullptr ) return GENERIC_CONTAINER_BAD_HEAD;
    GC_TRY( return gc_active->pop() );
  }

  int GC_reset_head()
  {
    if ( gc_active == nullptr ) return GENERIC_CONTAINER_BAD_HEAD;
    GC_TRY( return gc_active->reset() );
  }

  int GC_print_content_types()
  {
    if ( gc_active == nullptr ) return GENERIC_CONTAINER_BAD_HEAD;
    GC_TRY( gc_active->top()->print_content_types( cout ) );
    return GENERIC_CONTAINER_OK;
  }

  int GC_dump()
  {
    if ( gc_active == nullptr ) return GENERIC_CONTAINER_BAD_HEAD;
    GC_TRY( gc_active->top()->dump( cout ) );
    return GENERIC_CONTAINER_OK;
  }

  int GC_get_type()
  {
    if ( gc_active == nullptr ) return -1;
    GC_TRY_RET( return static_cast<int>( gc_active->top()->get_type() ), -1 );
  }

  char const * GC_get_type_name()
  {
    static char const * empty{ "" };
    if ( gc_active == nullptr ) return empty;
    GC_TRY_RET( return gc_active->top()->get_type_name().data(), empty );
  }

  //..............................................................................

  int GC_set_bool( int const a )
  {
    if ( gc_active == nullptr ) return GENERIC_CONTAINER_BAD_HEAD;
    GC_TRY( gc_active->top()->set_bool( a ? true : false ) );
    return GENERIC_CONTAINER_OK;
  }

  int GC_set_int( int const a )
  {
    if ( gc_active == nullptr ) return GENERIC_CONTAINER_BAD_HEAD;
    GC_TRY( gc_active->top()->set_int( a ) );
    return GENERIC_CONTAINER_OK;
  }

  int GC_set_real( double const a )
  {
    if ( gc_active == nullptr ) return GENERIC_CONTAINER_BAD_HEAD;
    GC_TRY( gc_active->top()->set_real( a ) );
    return GENERIC_CONTAINER_OK;
  }

  int GC_set_complex( c_complex_type const * a )
  {
    if ( gc_active == nullptr ) return GENERIC_CONTAINER_BAD_HEAD;
    if ( a == nullptr ) return GENERIC_CONTAINER_NO_DATA;
    GC_TRY( gc_active->top()->set_complex( a->real, a->imag ) );
    return GENERIC_CONTAINER_OK;
  }

  int GC_set_complex2( double const re, double const im )
  {
    if ( gc_active == nullptr ) return GENERIC_CONTAINER_BAD_HEAD;
    GC_TRY( gc_active->top()->set_complex( re, im ) );
    return GENERIC_CONTAINER_OK;
  }

  int GC_set_string( char const a[] )
  {
    if ( gc_active == nullptr ) return GENERIC_CONTAINER_BAD_HEAD;
    if ( a == nullptr ) return GENERIC_CONTAINER_NO_DATA;  // string_view(nullptr) is UB
    GC_TRY( gc_active->top()->set_string( a ) );
    return GENERIC_CONTAINER_OK;
  }

  //..............................................................................

  int GC_get_bool()
  {
    if ( gc_active == nullptr ) return 0;
    GC_TRY_RET( return std::as_const( *gc_active->top() ).get_bool() ? 1 : 0, 0 );
  }

  int GC_get_int()
  {
    if ( gc_active == nullptr ) return 0;
    GC_TRY_RET( return std::as_const( *gc_active->top() ).get_int(), 0 );
  }

  long GC_get_long()
  {
    if ( gc_active == nullptr ) return 0;
    // The C API intentionally exposes `long`, which is 32 bit on Windows,
    // while GenericContainer stores integer values as int64_t.  Keep the
    // existing C ABI and conversion semantics, but make the narrowing
    // explicit so MSVC does not emit C4244 at every consumer build.
    GC_TRY_RET( return static_cast<long>( std::as_const( *gc_active->top() ).get_long() ), 0 );
  }

  double GC_get_real()
  {
    if ( gc_active == nullptr ) return 0;
    GC_TRY_RET( return std::as_const( *gc_active->top() ).get_real(), GC_NAN );
  }

  c_complex_type GC_get_complex()
  {
    c_complex_type tmp{ 0, 0 };
    if ( gc_active != nullptr )
    {
      GC_TRY_RET(
        complex_type const t = std::as_const( *gc_active->top() ).get_complex();
        tmp.real             = t.real();
        tmp.imag             = t.imag();
        return tmp,
        ( c_complex_type{ GC_NAN, GC_NAN } ) );
    }
    return tmp;
  }

  double GC_get_complex_re()
  {
    if ( gc_active == nullptr ) return 0;
    GC_TRY_RET( return std::as_const( *gc_active->top() ).get_complex().real(), GC_NAN );
  }

  double GC_get_complex_im()
  {
    if ( gc_active == nullptr ) return 0;
    GC_TRY_RET( return std::as_const( *gc_active->top() ).get_complex().imag(), GC_NAN );
  }

  char const * GC_get_string()
  {
    if ( gc_active == nullptr ) return nullptr;
    GC_TRY_RET( return std::as_const( *gc_active->top() ).get_string().data(), "" );
  }

  //..............................................................................

  int GC_push_bool( int const a )
  {
    if ( gc_active == nullptr ) return GENERIC_CONTAINER_BAD_HEAD;
    GC_TRY( gc_active->top()->push_bool( a != 0 ) );
    return GENERIC_CONTAINER_OK;
  }

  int GC_push_int( int const a )
  {
    if ( gc_active == nullptr ) return GENERIC_CONTAINER_BAD_HEAD;
    GC_TRY( gc_active->top()->push_int( a ) );
    return GENERIC_CONTAINER_OK;
  }

  int GC_push_real( double const a )
  {
    if ( gc_active == nullptr ) return GENERIC_CONTAINER_BAD_HEAD;
    GC_TRY( gc_active->top()->push_real( a ) );
    return GENERIC_CONTAINER_OK;
  }

  int GC_push_complex( c_complex_type const * a )
  {
    if ( gc_active == nullptr ) return GENERIC_CONTAINER_BAD_HEAD;
    if ( a == nullptr ) return GENERIC_CONTAINER_NO_DATA;
    GC_TRY( gc_active->top()->push_complex( a->real, a->imag ) );
    return GENERIC_CONTAINER_OK;
  }

  int GC_push_complex2( double const re, double const im )
  {
    if ( gc_active == nullptr ) return GENERIC_CONTAINER_BAD_HEAD;
    GC_TRY( gc_active->top()->push_complex( re, im ) );
    return GENERIC_CONTAINER_OK;
  }

  int GC_push_string( char const a[] )
  {
    if ( gc_active == nullptr ) return GENERIC_CONTAINER_BAD_HEAD;
    if ( a == nullptr ) return GENERIC_CONTAINER_NO_DATA;  // string_view(nullptr) is UB
    GC_TRY( gc_active->top()->push_string( a ) );
    return GENERIC_CONTAINER_OK;
  }

  //..............................................................................

  int GC_get_bool_at_pos( int const pos )
  {
    if ( gc_active == nullptr ) return 0;
    GC_TRY_RET( return c_bool_at( std::as_const( *gc_active->top() ), c_index( pos ), "GC_get_bool_at_pos" ) ? 1 : 0, 0 );
  }

  int GC_get_int_at_pos( int const pos )
  {
    if ( gc_active == nullptr ) return 0;
    GC_TRY_RET( return c_int_at( std::as_const( *gc_active->top() ), c_index( pos ), "GC_get_int_at_pos" ), 0 );
  }

  double GC_get_real_at_pos( int const pos )
  {
    if ( gc_active == nullptr ) return 0;
    GC_TRY_RET( return std::as_const( *gc_active->top() ).get_number_at( c_index( pos ), "GC_get_real_at_pos" ), GC_NAN );
  }

  c_complex_type GC_get_complex_at_pos( int const pos )
  {
    c_complex_type tmp;
    tmp.real = tmp.imag = 0;
    if ( gc_active != nullptr )
    {
      GC_TRY_RET(
        std::as_const( *gc_active->top() ).get_complex_number_at( c_index( pos ), tmp.real, tmp.imag, "GC_get_complex_at_pos" );
        return tmp,
        ( c_complex_type{ GC_NAN, GC_NAN } ) );
    }
    return tmp;
  }

  double GC_get_complex_real_at_pos( int const pos )
  {
    real_type re = 0, im = 0;
    if ( gc_active != nullptr )
    {
      GC_TRY_RET(
        std::as_const( *gc_active->top() ).get_complex_number_at( c_index( pos ), re, im, "GC_get_complex_real_at_pos" );
        return re,
        GC_NAN );
    }
    return re;
  }

  double GC_get_complex_imag_at_pos( int const pos )
  {
    real_type re = 0, im = 0;
    if ( gc_active != nullptr )
    {
      GC_TRY_RET(
        std::as_const( *gc_active->top() ).get_complex_number_at( c_index( pos ), re, im, "GC_get_complex_imag_at_pos" );
        return im,
        GC_NAN );
    }
    return im;
  }

  char const * GC_get_string_at_pos( int const pos )
  {
    if ( gc_active == nullptr ) return nullptr;
    GC_TRY_RET( return c_string_at( std::as_const( *gc_active->top() ), c_index( pos ), "GC_get_string_at_pos" ).data(), "" );
  }

  //..............................................................................

  double GC_get_real_at_coor( int const i, int const j )
  {
    if ( gc_active == nullptr ) return 0;
    GC_TRY_RET(
      return std::as_const( *gc_active->top() ).get_real_at( c_index( i ), c_index( j ), "GC_get_real_at_coor" ),
      GC_NAN );
  }

  c_complex_type GC_get_complex_at_coor( int const i, int const j )
  {
    c_complex_type tmp;
    tmp.real = tmp.imag = 0;
    if ( gc_active != nullptr )
    {
      GC_TRY_RET(
        complex_type const res{ std::as_const( *gc_active->top() ).get_complex_at( c_index( i ), c_index( j ), "GC_get_complex_at_coor" ) };
        tmp.real = res.real();
        tmp.imag = res.imag();
        return tmp,
        ( c_complex_type{ GC_NAN, GC_NAN } ) );
    }
    return tmp;
  }

  double GC_get_complex_real_at_coor( int const i, int const j )
  {
    if ( gc_active == nullptr ) return 0;
    GC_TRY_RET(
      return std::as_const( *gc_active->top() ).get_complex_at( c_index( i ), c_index( j ), "GC_get_complex_real_at_coor" ).real(),
      GC_NAN );
  }

  double GC_get_complex_imag_at_coor( int const i, int const j )
  {
    if ( gc_active == nullptr ) return 0;
    GC_TRY_RET(
      return std::as_const( *gc_active->top() ).get_complex_at( c_index( i ), c_index( j ), "GC_get_complex_imag_at_coor" ).imag(),
      GC_NAN );
  }

  //..............................................................................

  int GC_set_empty_vector_of_bool()
  {
    if ( gc_active == nullptr ) return GENERIC_CONTAINER_BAD_HEAD;
    GC_TRY( gc_active->top()->set_vec_bool() );
    return GENERIC_CONTAINER_OK;
  }

  int GC_set_empty_vector_of_int()
  {
    if ( gc_active == nullptr ) return GENERIC_CONTAINER_BAD_HEAD;
    GC_TRY( gc_active->top()->set_vec_int() );
    return GENERIC_CONTAINER_OK;
  }

  int GC_set_empty_vector_of_real()
  {
    if ( gc_active == nullptr ) return GENERIC_CONTAINER_BAD_HEAD;
    GC_TRY( gc_active->top()->set_vec_real() );
    return GENERIC_CONTAINER_OK;
  }

  int GC_set_empty_vector_of_complex()
  {
    if ( gc_active == nullptr ) return GENERIC_CONTAINER_BAD_HEAD;
    GC_TRY( gc_active->top()->set_vec_complex() );
    return GENERIC_CONTAINER_OK;
  }

  int GC_set_empty_vector_of_string()
  {
    if ( gc_active == nullptr ) return GENERIC_CONTAINER_BAD_HEAD;
    GC_TRY( gc_active->top()->set_vec_string() );
    return GENERIC_CONTAINER_OK;
  }

  //..............................................................................

  int GC_set_vector_of_bool( int const * a, int const nelem )
  {
    if ( gc_active == nullptr ) return GENERIC_CONTAINER_BAD_HEAD;
    if ( nelem < 0 || ( nelem > 0 && a == nullptr ) ) return GENERIC_CONTAINER_NO_DATA;
    GC_TRY(
      vec_bool_type & v{ gc_active->top()->set_vec_bool( static_cast<std::size_t>( nelem ) ) };
      for ( std::size_t i{ 0 }; i < static_cast<std::size_t>( nelem ); ++i ) v[i] = a[i] != 0 );
    return GENERIC_CONTAINER_OK;
  }

  //..............................................................................

  int GC_set_vector_of_int( int const * a, int const nelem )
  {
    if ( gc_active == nullptr ) return GENERIC_CONTAINER_BAD_HEAD;
    if ( nelem < 0 || ( nelem > 0 && a == nullptr ) ) return GENERIC_CONTAINER_NO_DATA;
    GC_TRY(
      vec_int_type & v{ gc_active->top()->set_vec_int( static_cast<std::size_t>( nelem ) ) };
      std::copy_n( a, nelem, v.begin() ) );
    return GENERIC_CONTAINER_OK;
  }

  int GC_set_vector_of_real( double const * a, int const nelem )
  {
    if ( gc_active == nullptr ) return GENERIC_CONTAINER_BAD_HEAD;
    if ( nelem < 0 || ( nelem > 0 && a == nullptr ) ) return GENERIC_CONTAINER_NO_DATA;
    GC_TRY(
      vec_real_type & v{ gc_active->top()->set_vec_real( static_cast<std::size_t>( nelem ) ) };
      std::copy_n( a, nelem, v.begin() ) );
    return GENERIC_CONTAINER_OK;
  }

  int GC_set_vector_of_complex( double const * re, double const * im, int const nelem )
  {
    if ( gc_active == nullptr ) return GENERIC_CONTAINER_BAD_HEAD;
    if ( nelem < 0 || ( nelem > 0 && ( re == nullptr || im == nullptr ) ) ) return GENERIC_CONTAINER_NO_DATA;
    GC_TRY(
      vec_complex_type & v{ gc_active->top()->set_vec_complex( static_cast<std::size_t>( nelem ) ) };
      for ( std::size_t i{ 0 }; i < static_cast<std::size_t>( nelem ); ++i ) v[i] = complex_type( re[i], im[i] ) );
    return GENERIC_CONTAINER_OK;
  }

  int GC_set_vector_of_string( char const ** a, int const nelem )
  {
    if ( gc_active == nullptr ) return GENERIC_CONTAINER_BAD_HEAD;
    if ( nelem < 0 || ( nelem > 0 && a == nullptr ) ) return GENERIC_CONTAINER_NO_DATA;
    for ( int i{ 0 }; i < nelem; ++i )
      if ( a[i] == nullptr ) return GENERIC_CONTAINER_NO_DATA;
    GC_TRY(
      vec_string_type & v{ gc_active->top()->set_vec_string( static_cast<std::size_t>( nelem ) ) };
      for ( std::size_t i{ 0 }; i < static_cast<std::size_t>( nelem ); ++i ) v[i] = a[i] );
    return GENERIC_CONTAINER_OK;
  }

  //..............................................................................

  int GC_set_vector( int const nelem )
  {
    if ( gc_active == nullptr ) return GENERIC_CONTAINER_BAD_HEAD;
    if ( nelem < 0 ) return GENERIC_CONTAINER_NO_DATA;
    GC_TRY( gc_active->top()->set_vector( static_cast<unsigned>( nelem ) ) );
    return GENERIC_CONTAINER_OK;
  }

  int GC_set_empty_vector()
  {
    if ( gc_active == nullptr ) return GENERIC_CONTAINER_BAD_HEAD;
    GC_TRY( gc_active->top()->set_vector() );
    return GENERIC_CONTAINER_OK;
  }

  int GC_get_vector_size()
  {
    if ( gc_active == nullptr ) return 0;
    GC_TRY_RET( return static_cast<int>( gc_active->top()->get_num_elements() ), 0 );
  }

  int GC_get_matrix_num_rows()
  {
    if ( gc_active == nullptr ) return 0;
    GC_TRY_RET( return static_cast<int>( gc_active->top()->num_rows() ), 0 );
  }

  int GC_get_matrix_num_cols()
  {
    if ( gc_active == nullptr ) return 0;
    GC_TRY_RET( return static_cast<int>( gc_active->top()->num_cols() ), 0 );
  }

  int GC_push_vector_position( int const pos )
  {
    if ( gc_active == nullptr ) return GENERIC_CONTAINER_BAD_HEAD;
    if ( pos < 0 ) return GENERIC_CONTAINER_NO_DATA;
    GC_TRY( return gc_active->push_vector_position( static_cast<unsigned>( pos ) ) );
  }

  //..............................................................................

  int GC_set_map()
  {
    if ( gc_active == nullptr ) return GENERIC_CONTAINER_BAD_HEAD;
    GC_TRY( gc_active->top()->set_map() );
    return GENERIC_CONTAINER_OK;
  }

  //!
  //! Set the position of insertion point is at the `pos` element
  //! of the actual map.
  //!

  int GC_push_map_position( char const pos[] )
  {
    if ( gc_active == nullptr ) return GENERIC_CONTAINER_BAD_HEAD;
    if ( pos == nullptr ) return GENERIC_CONTAINER_NO_DATA;
    GC_TRY( return gc_active->push_map_position( pos ) );
  }

  int GC_init_map_key()
  {
    if ( gc_active == nullptr ) return GENERIC_CONTAINER_BAD_HEAD;
    GC_TRY( return gc_active->init_map_key() );
  }

  char const * GC_get_next_key( void )
  {
    if ( gc_active == nullptr ) return nullptr;
    GC_TRY_RET( return gc_active->next_map_key().data(), "" );
  }

}  // close extern "C"

#endif  // DOXYGEN_SHOULD_SKIP_THIS

//
// eof: GenericContainerCinterface.cc
//
