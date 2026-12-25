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
// file: GenericContainer_ffi.cc
//
// Implementation is C++ (it constructs/destroys GenericContainer instances,
// calls its methods and catches its exceptions), but nothing but the plain
// C types declared in GenericContainer_ffi.h ever crosses the exported ABI.
//

#include "GenericContainer/GenericContainer_ffi.h"
#include "GenericContainer/GenericContainer.hh"

#include <stdexcept>
#include <string>
#include <utility>

using GC_namespace::GenericContainer;

namespace
{

  // thread_local: each thread sees only errors from calls it made itself.
  thread_local std::string g_last_error;

  inline void
  clear_error()
  {
    g_last_error.clear();
  }

  // Called from catch handlers of extern "C" functions: an allocation failure
  // here must not escape into the C caller.
  inline void
  set_error( char const * msg ) noexcept
  {
    try
    {
      g_last_error = msg;
    }
    catch ( ... )
    {
      g_last_error.clear();
    }
  }

  inline GenericContainer *
  as_gc( gc_handle_t h )
  {
    return static_cast<GenericContainer *>( h );
  }

}  // namespace

extern "C" {

// -----------------------------------------------------------------------------
//  Lifecycle
// -----------------------------------------------------------------------------

gc_handle_t
gc_new( void )
{
  clear_error();
  try
  {
    return new GenericContainer();
  }
  catch ( std::exception const & e )
  {
    set_error( e.what() );
  }
  catch ( ... )
  {
    set_error( "gc_new: unknown error" );
  }
  return nullptr;
}

void
gc_free( gc_handle_t h )
{
  clear_error();
  delete as_gc( h );
}

// -----------------------------------------------------------------------------
//  Scalar convenience accessors
// -----------------------------------------------------------------------------

#define GC_FFI_SET( NAME, CTYPE, EXPR )                                \
  void NAME( gc_handle_t h, CTYPE v )                                  \
  {                                                                     \
    clear_error();                                                     \
    if ( !h ) { set_error( #NAME ": null handle" ); return; }          \
    try { EXPR; }                                                      \
    catch ( std::exception const & e ) { set_error( e.what() ); }      \
    catch ( ... ) { set_error( #NAME ": unknown error" ); }            \
  }

GC_FFI_SET( gc_set_bool, int, as_gc( h )->set_bool( v != 0 ) )
GC_FFI_SET( gc_set_int32, int32_t, as_gc( h )->set_int( v ) )
GC_FFI_SET( gc_set_int64, int64_t, as_gc( h )->set_long( v ) )
GC_FFI_SET( gc_set_real, double, as_gc( h )->set_real( v ) )
// NULL is rejected (error + unchanged container), like GC_set_string() of the C API:
// silently storing "" would hide a bug of the caller (a nil passed by the binding)
GC_FFI_SET( gc_set_string, char const *, if ( !v ) throw std::invalid_argument( "gc_set_string: null string" ); as_gc( h )->set_string( v ) )

#undef GC_FFI_SET

#define GC_FFI_GET( NAME, RTYPE, SENTINEL, EXPR )                       \
  RTYPE NAME( gc_handle_t h )                                           \
  {                                                                      \
    clear_error();                                                      \
    if ( !h ) { set_error( #NAME ": null handle" ); return SENTINEL; }  \
    try { return EXPR; }                                                \
    catch ( std::exception const & e ) { set_error( e.what() ); }       \
    catch ( ... ) { set_error( #NAME ": unknown error" ); }             \
    return SENTINEL;                                                    \
  }

GC_FFI_GET( gc_get_bool, int, 0, std::as_const( *as_gc( h ) ).get_bool() ? 1 : 0 )
GC_FFI_GET( gc_get_int32, int32_t, 0, std::as_const( *as_gc( h ) ).get_int() )
// like GC_get_long64(): a 32 bit INTEGER is widened losslessly
GC_FFI_GET( gc_get_int64, int64_t, 0,
            ( std::as_const( *as_gc( h ) ).get_type() == GC_namespace::GC_type::INTEGER
                ? static_cast<int64_t>( std::as_const( *as_gc( h ) ).get_int() )
                : static_cast<int64_t>( std::as_const( *as_gc( h ) ).get_long() ) ) )
GC_FFI_GET( gc_get_real, double, 0.0, std::as_const( *as_gc( h ) ).get_real() )
GC_FFI_GET( gc_get_string, char const *, "", std::as_const( *as_gc( h ) ).get_string().c_str() )

#undef GC_FFI_GET

// -----------------------------------------------------------------------------
//  Introspection
// -----------------------------------------------------------------------------

int
gc_type( gc_handle_t h )
{
  clear_error();
  if ( !h )
  {
    set_error( "gc_type: null handle" );
    return -1;
  }
  return static_cast<int>( as_gc( h )->get_type() );
}

char const *
gc_type_name( gc_handle_t h )
{
  clear_error();
  if ( !h )
  {
    set_error( "gc_type_name: null handle" );
    return "";
  }
  return GC_namespace::to_string( as_gc( h )->get_type() ).data();
}

// -----------------------------------------------------------------------------
//  Error handling
// -----------------------------------------------------------------------------

char const *
gc_last_error( void )
{
  return g_last_error.c_str();
}

}  // extern "C"

//
// eof: GenericContainer_ffi.cc
//
