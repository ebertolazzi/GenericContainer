/*--------------------------------------------------------------------------*\
 |                                                                          |
 |  Copyright (C) 2013                                                      |
 |                                                                          |
 |         , __                 , __                                        |
 |        /|/  \               /|/  \                                       |
 |         | __/ _   ,_         | __/ _   ,_                                |
 |         |   \|/  /  |  |   | |   \|/  /  |  |   |                        |
 |         |(__/|__/   |_/ \_/|/|(__/|__/   |_/ \_/|/                       |
 |                           \|                   \|                        |
 |                                                                          |
 |      E.Bertolazzi, F.Biral, P.Bosetti                                    |
 |      Dipartimento di Ingegneria Industriale                              |
 |      Università degli Studi di Trento                                    |
 |      email: enrico.bertolazzi@unitn.it                                   |
 |                                                                          |
\*--------------------------------------------------------------------------*/
//
// FILE: GenericContainerInterface_lua.cc
//

#include "GenericContainer/GenericContainerInterface_lua.hh"

#ifndef DOXYGEN_SHOULD_SKIP_THIS

#ifdef __GNUC__
#pragma GCC diagnostic ignored "-Wimplicit-fallthrough"
#pragma GCC diagnostic ignored "-Wold-style-cast"
#pragma GCC diagnostic ignored "-Wpadded"
#endif
#ifdef __clang__
#pragma clang diagnostic ignored "-Wc++98-compat"
#pragma clang diagnostic ignored "-Wc++98-compat-pedantic"
#pragma clang diagnostic ignored "-Wimplicit-fallthrough"
#pragma clang diagnostic ignored "-Wold-style-cast"
#pragma clang diagnostic ignored "-Wpadded"
#pragma clang diagnostic ignored "-Wc++11-long-long"
#endif

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <charconv>
#include <climits>
#include <format>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#ifdef USE_SYSTEM_LUA
#include <lua.hpp>
#else
extern "C"
{
#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"
}
#endif

// load string.h for strlen
#include <string.h>

namespace GC_namespace
{

  using std::string;

  // lua_Integer <-> long_type is a plain copy: the two must have the very same
  // width and signedness (no silent narrowing in either direction).
  static_assert( sizeof( lua_Integer ) == sizeof( long_type ), "lua_Integer and GC long_type must have the same size" );
  static_assert( std::is_signed_v<lua_Integer> == std::is_signed_v<long_type>, "lua_Integer and GC long_type must have the same signedness" );

  //
  // Conversion rules (Lua -> GenericContainer)
  //
  //  - Lua integer  -> INTEGER if it fits in int32, LONG otherwise;
  //  - Lua float    -> REAL (an integral float such as 3.0 stays REAL);
  //  - boolean/string -> BOOL/STRING (strings may contain embedded zeros);
  //  - table whose keys are exactly 1..n (n >= 1) -> vector. VEC_BOOL, VEC_INTEGER,
  //    VEC_LONG, VEC_STRING or VEC_REAL when all the elements share that type
  //    (integers and floats mixed give VEC_REAL if every integer is exactly
  //    representable as a double), otherwise a generic VECTOR;
  //  - any other table (string keys, mixed keys, holes, 0/negative/non-integer
  //    numeric keys) -> MAP; numeric keys become their text form
  //    ("3", "-1", "2.5"). Two keys with the same text form (e.g. 1 and "1")
  //    are an error, never a silent overwrite;
  //  - empty table -> empty MAP (a Lua table cannot tell an empty array from an
  //    empty map);
  //  - function/userdata/thread values nested in a table are skipped in a map and
  //    become an empty element in a vector (indices are preserved); keys that are
  //    not numbers or strings raise an error;
  //  - limits (error, never a crash): tables nested deeper than max_table_depth
  //    and more than max_nodes entries converted in one call (a DAG such as
  //    t = {t, t} repeated 40 times has 2^40 leaves).
  //
  // Conversion rules (GenericContainer -> Lua)
  //
  //  - BOOL/INTEGER/LONG/REAL/STRING -> boolean/integer/integer/float/string;
  //  - VEC_* and VECTOR -> array table 1..n; MAP -> table with string keys
  //    (a key such as "1" stays the STRING "1", it is never turned into the
  //    integer 1: the round trip of {10, 20, x = 3} is a MAP with keys "1","2","x");
  //  - COMPLEX -> {re = ..., im = ...}; VEC_COMPLEX -> array of such tables;
  //  - MAT_INTEGER/MAT_LONG/MAT_REAL/MAT_COMPLEX -> array of ROWS: m[i][j] is
  //    the element in row i, column j (1-based) of the (column-major) matrix;
  //  - NOTYPE (at top level only: nil) and POINTER/VEC_POINTER cannot be
  //    represented: nested inside a vector or a map they raise an error that
  //    names the path (`$.a[2].b`), never a nil that would punch a hole in the
  //    array or silently drop the key;
  //  - same depth limit as Lua -> GC (max_table_depth nested tables).
  //
  // Every entry point records lua_gettop() on entry and restores it on every
  // exit, exceptions included (StackGuard), and runs the code that can raise a
  // Lua error (metamethods of _G, out of memory) inside lua_pcall via a
  // trampoline: a Lua error becomes a std::runtime_error, a C++ exception never
  // crosses a Lua C frame, and a Lua longjmp never skips a C++ destructor that
  // owns resources (only trivially destructible locals are live in the
  // trampolined code; the converted result is owned by the caller's frame).
  //

  static constexpr int         max_table_depth = 200;
  static constexpr std::size_t max_nodes       = std::size_t( 1 ) << 22;  // 4'194'304, as the YAML loader

  struct StackGuard
  {
    lua_State * L;
    int         top;
    explicit StackGuard( lua_State * L_in ) : L( L_in ), top( lua_gettop( L_in ) ) {}
    ~StackGuard() { lua_settop( L, top ); }
    StackGuard( StackGuard const & )             = delete;
    StackGuard & operator=( StackGuard const & ) = delete;
  };

  static void need_stack( lua_State * L, int n )
  {
    GC_assert( lua_checkstack( L, n ) != 0, "GenericContainer Lua interface: Lua stack overflow" );
  }

  static inline int table_size_hint( std::size_t n )
  {
    return n > std::size_t( INT_MAX ) ? INT_MAX : int( n );
  }

  /*
  //   _                                _            _
  //  | |_ _ __ __ _ _ __ ___  _ __   | |_   _ _ __ | |_ _ __   ___
  //  | __| '__/ _` | '_ ` _ \| '_ \  | | | | | '_ \| __| '_ \ / _ \
  //  | |_| | | (_| | | | | | | |_) | | | |_| | | | | |_| | | |  __/
  //   \__|_|  \__,_|_| |_| |_| .__/  |_|\__,_|_| |_|\__|_| |_|\___|
  //                          |_|
  */

  struct ProtectedCtx
  {
    void ( *invoke )( lua_State *, void * ) = nullptr;
    void *      fn                          = nullptr;
    std::string msg;
    bool        failed = false;
  };

  // lua_CFunction run by lua_pcall: no C++ exception may leave it (it would
  // cross the Lua C frames), so it is stored and rethrown by run_protected.
  static int protected_trampoline( lua_State * L )
  {
    ProtectedCtx * ctx = static_cast<ProtectedCtx *>( lua_touserdata( L, 1 ) );
    try
    {
      ctx->invoke( L, ctx->fn );
    }
    catch ( std::exception const & e )
    {
      ctx->failed = true;
      try
      {
        ctx->msg = e.what();
      }
      catch ( ... )
      {
        ctx->msg.clear();
      }
    }
    catch ( void * )
    {
      // If Lua is compiled as C++ (e.g. USE_SYSTEM_LUA, LUAI_THROW = throw) its own
      // error is a thrown object pointer (lua_longjmp *): it must reach lua_pcall's
      // handler, so it is not swallowed here. This library never throws raw pointers.
      // The bundled Lua is built as C (longjmp): this handler is never entered.
      throw;
    }
    catch ( ... )
    {
      ctx->failed = true;
      ctx->msg    = "unknown C++ exception";
    }
    return 0;
  }

  // Run f(lua_State *) in protected mode. f executes in a fresh Lua C frame
  // whose index 1 is the trampoline's own argument; the caller's stack is not
  // touched. Lua errors and C++ exceptions raised by f are rethrown here as
  // std::runtime_error (the Lua error message stays on the stack: callers own a
  // StackGuard).
  template <class F> static void run_protected( lua_State * L, F && f )
  {
    using Fn = std::remove_reference_t<F>;
    ProtectedCtx ctx;
    ctx.fn     = const_cast<void *>( static_cast<void const *>( &f ) );
    ctx.invoke = []( lua_State * S, void * p ) { ( *static_cast<Fn *>( p ) )( S ); };
    need_stack( L, 4 );
    lua_pushcfunction( L, &protected_trampoline );
    lua_pushlightuserdata( L, &ctx );
    int const status = lua_pcall( L, 1, 0, 0 );
    if ( status != LUA_OK )
    {
      char const * msg = lua_tostring( L, -1 );
      throw_runtime_error( "GenericContainer Lua interface: Lua error: {}", msg != nullptr ? msg : "(error object is not a string)" );
    }
    if ( ctx.failed ) throw std::runtime_error( ctx.msg );
  }

  static int traceback_handler( lua_State * L )
  {
    char const * msg = lua_tostring( L, 1 );
    if ( msg == nullptr )
    {  // error object is not a string?
      if ( luaL_callmeta( L, 1, "__tostring" ) && lua_type( L, -1 ) == LUA_TSTRING ) return 1;
      msg = lua_pushfstring( L, "(error object is a %s value)", luaL_typename( L, 1 ) );
    }
    luaL_traceback( L, L, msg, 1 );
    return 1;
  }

  // lua_pcall with a traceback message handler; function and arguments are on
  // the stack, results (or the error message) replace them.
  static int pcall_traceback( lua_State * L, int nargs, int nres )
  {
    int const base = lua_gettop( L ) - nargs;
    lua_pushcfunction( L, &traceback_handler );
    lua_insert( L, base );
    int const status = lua_pcall( L, nargs, nres, base );
    lua_remove( L, base );
    return status;
  }

  /*
  //   _                _           ____  ____
  //  | |_   _  __ _   | |_ ___    / ___|/ ___|
  //  | | | | |/ _` |  | __/ _ \  | |  _| |
  //  | | |_| | (_| |  | || (_) | | |_| | |___
  //  |_|\__,_|\__,_|___\__\___/___\____|\____|
  //               |_____|    |_____|
  */

  // Work done by one top-level conversion (cap on the number of entries).
  struct ConvCtx
  {
    std::size_t nodes = 0;
    void        charge( std::size_t n )
    {
      nodes += n;
      GC_assert( nodes <= max_nodes, "Lua table to GenericContainer: more than {} entries (shared sub-tables expand exponentially?)", max_nodes );
    }
  };

  static void lua_table_to_GC( lua_State * L, int tidx, GenericContainer & gc, int depth, ConvCtx & cx );

  enum class ElemKind
  {
    BOOL,
    INT,
    LONG,
    REAL,
    STRING,
    OTHER
  };

  static inline bool fits_int( lua_Integer i )
  {
    return i >= std::numeric_limits<int_type>::min() && i <= std::numeric_limits<int_type>::max();
  }

  static ElemKind elem_kind( lua_State * L, int idx )
  {
    switch ( lua_type( L, idx ) )
    {
      case LUA_TBOOLEAN: return ElemKind::BOOL;
      case LUA_TNUMBER:
        if ( lua_isinteger( L, idx ) ) return fits_int( lua_tointeger( L, idx ) ) ? ElemKind::INT : ElemKind::LONG;
        return ElemKind::REAL;
      case LUA_TSTRING: return ElemKind::STRING;
      default: return ElemKind::OTHER;
    }
  }

  static inline bool convertible_type( int t )
  {
    return t == LUA_TBOOLEAN || t == LUA_TNUMBER || t == LUA_TSTRING || t == LUA_TTABLE;
  }

  // Convert the value at stack index idx. Returns false (gc untouched) if the
  // Lua type has no GenericContainer counterpart.
  static bool lua_value_to_GC( lua_State * L, int idx, GenericContainer & gc, int depth, ConvCtx & cx )
  {
    idx = lua_absindex( L, idx );
    switch ( lua_type( L, idx ) )
    {
      case LUA_TBOOLEAN: gc.set_bool( lua_toboolean( L, idx ) != 0 ); return true;
      case LUA_TNUMBER:
        if ( lua_isinteger( L, idx ) )
        {
          lua_Integer const i = lua_tointeger( L, idx );
          if ( fits_int( i ) )
            gc.set_int( int_type( i ) );
          else
            gc.set_long( long_type( i ) );
        }
        else
        {
          gc.set_real( real_type( lua_tonumber( L, idx ) ) );
        }
        return true;
      case LUA_TSTRING:
      {
        std::size_t  len;
        char const * s = lua_tolstring( L, idx, &len );
        gc.set_string( std::string_view( s, len ) );
        return true;
      }
      case LUA_TTABLE: lua_table_to_GC( L, idx, gc, depth + 1, cx ); return true;
      default: return false;
    }
  }

  static void lua_array_to_GC( lua_State * L, int tidx, std::size_t n, GenericContainer & gc, int depth, ConvCtx & cx )
  {
    cx.charge( n );

    // classify the elements
    std::size_t nb = 0, ni = 0, nl = 0, nr = 0, ns = 0;
    bool        exact = true;  // integers exactly representable as double
    for ( std::size_t i = 1; i <= n; ++i )
    {
      lua_rawgeti( L, tidx, lua_Integer( i ) );
      switch ( elem_kind( L, -1 ) )
      {
        case ElemKind::BOOL: ++nb; break;
        case ElemKind::INT: ++ni; break;
        case ElemKind::LONG: ++nl; break;
        case ElemKind::REAL: ++nr; break;
        case ElemKind::STRING: ++ns; break;
        case ElemKind::OTHER: break;
      }
      if ( lua_isinteger( L, -1 ) )
      {
        lua_Integer const v = lua_tointeger( L, -1 );
        if ( v > ( lua_Integer( 1 ) << 53 ) || v < -( lua_Integer( 1 ) << 53 ) ) exact = false;
      }
      lua_pop( L, 1 );
    }

    if ( nb == n )
    {
      vec_bool_type & v = gc.set_vec_bool( n );
      for ( std::size_t i = 0; i < n; ++i )
      {
        lua_rawgeti( L, tidx, lua_Integer( i + 1 ) );
        v[i] = lua_toboolean( L, -1 ) != 0;
        lua_pop( L, 1 );
      }
    }
    else if ( ni == n )
    {
      vec_int_type & v = gc.set_vec_int( n );
      for ( std::size_t i = 0; i < n; ++i )
      {
        lua_rawgeti( L, tidx, lua_Integer( i + 1 ) );
        v[i] = int_type( lua_tointeger( L, -1 ) );
        lua_pop( L, 1 );
      }
    }
    else if ( ni + nl == n )
    {
      vec_long_type & v = gc.set_vec_long( n );
      for ( std::size_t i = 0; i < n; ++i )
      {
        lua_rawgeti( L, tidx, lua_Integer( i + 1 ) );
        v[i] = long_type( lua_tointeger( L, -1 ) );
        lua_pop( L, 1 );
      }
    }
    else if ( nr > 0 && ni + nl + nr == n && exact )
    {
      vec_real_type & v = gc.set_vec_real( n );
      for ( std::size_t i = 0; i < n; ++i )
      {
        lua_rawgeti( L, tidx, lua_Integer( i + 1 ) );
        v[i] = real_type( lua_tonumber( L, -1 ) );
        lua_pop( L, 1 );
      }
    }
    else if ( ns == n )
    {
      vec_string_type & v = gc.set_vec_string( n );
      for ( std::size_t i = 0; i < n; ++i )
      {
        lua_rawgeti( L, tidx, lua_Integer( i + 1 ) );
        std::size_t  len;
        char const * s = lua_tolstring( L, -1, &len );
        v[i].assign( s, len );
        lua_pop( L, 1 );
      }
    }
    else
    {
      vector_type & v = gc.set_vector( n );
      for ( std::size_t i = 0; i < n; ++i )
      {
        lua_rawgeti( L, tidx, lua_Integer( i + 1 ) );
        lua_value_to_GC( L, -1, v[i], depth, cx );  // unsupported -> element left empty
        lua_pop( L, 1 );
      }
    }
  }

  static void lua_map_to_GC( lua_State * L, int tidx, GenericContainer & gc, int depth, ConvCtx & cx )
  {
    map_type & m = gc.set_map();
    lua_pushnil( L );  // first key
    while ( lua_next( L, tidx ) != 0 )
    {
      cx.charge( 1 );
      // key at -2, value at -1. Never call lua_tolstring on a numeric key:
      // it would convert the key in place and confuse lua_next.
      // The key is a view (into the Lua string or into a local buffer): no
      // object with a destructor is alive while Lua code can raise an error.
      char             buf[64];
      std::string_view key;
      switch ( lua_type( L, -2 ) )
      {
        case LUA_TSTRING:
        {
          std::size_t  len;
          char const * s = lua_tolstring( L, -2, &len );
          key            = std::string_view( s, len );
        }
        break;
        case LUA_TNUMBER:
          if ( lua_isinteger( L, -2 ) )
          {
            auto const r = std::to_chars( buf, buf + sizeof buf, static_cast<long long>( lua_tointeger( L, -2 ) ) );
            key          = std::string_view( buf, std::size_t( r.ptr - buf ) );
          }
          else
          {
            auto const r = std::format_to_n( buf, std::ptrdiff_t( sizeof buf ), "{}", double( lua_tonumber( L, -2 ) ) );
            key          = std::string_view( buf, std::size_t( r.out - buf ) );
          }
          break;
        default: GC_assert( false, "Lua table to GenericContainer: key of type '{}' is not supported", luaL_typename( L, -2 ) );
      }
      if ( convertible_type( lua_type( L, -1 ) ) )
      {
        auto const res = m.try_emplace( std::string( key ) );
        GC_assert( res.second, "Lua table to GenericContainer: duplicate key '{}' after conversion to text", key );
        lua_value_to_GC( L, -1, res.first->second, depth, cx );
      }
      lua_pop( L, 1 );  // removes `value'; keeps `key' for next iteration
    }
  }

  // table at index tidx; depth = number of tables entered, this one included
  static void lua_table_to_GC( lua_State * L, int tidx, GenericContainer & gc, int depth, ConvCtx & cx )
  {
    GC_assert( depth <= max_table_depth, "Lua table to GenericContainer: tables nested deeper than {} levels (cyclic table?)", max_table_depth );
    need_stack( L, 8 );
    tidx = lua_absindex( L, tidx );

    // decide array vs map: the keys must be exactly the integers 1..n
    std::size_t n     = 0;
    bool        array = true;
    lua_Integer maxk  = 0;
    lua_pushnil( L );
    while ( lua_next( L, tidx ) != 0 )
    {
      lua_pop( L, 1 );  // value; key stays
      ++n;
      if ( lua_isinteger( L, -1 ) && lua_tointeger( L, -1 ) >= 1 )
      {
        if ( lua_tointeger( L, -1 ) > maxk ) maxk = lua_tointeger( L, -1 );
      }
      else
      {
        array = false;
        lua_pop( L, 1 );  // key, loop is abandoned
        break;
      }
    }
    if ( n > 0 && array && lua_Integer( n ) == maxk )
      lua_array_to_GC( L, tidx, n, gc, depth, cx );
    else
      lua_map_to_GC( L, tidx, gc, depth, cx );
  }

  /*
  //    ____  ____    _           _
  //   / ___|/ ___|  | |_ ___    | |_   _  __ _
  //  | |  _| |      | __/ _ \   | | | | |/ _` |
  //  | |_| | |___   | || (_) |  | | |_| | (_| |
  //   \____|\____|___\__\___/___|_|\__,_|\__,_|
  //             |_____|    |_____|
  */

  // Location of an element, for error messages only (trivially destructible,
  // linked through the C++ stack: nothing is allocated while converting).
  struct PathNode
  {
    PathNode const * parent;
    char const *     key;  // map key, or nullptr for a vector element
    std::size_t      n;    // key length, or element index (0-based)
  };

  static std::string path_string( PathNode const * p )
  {
    std::vector<PathNode const *> chain;
    for ( ; p != nullptr; p = p->parent ) chain.push_back( p );
    std::string s = "$";
    for ( auto it = chain.rbegin(); it != chain.rend(); ++it )
    {
      if ( ( *it )->key != nullptr )
      {
        s += '.';
        s.append( ( *it )->key, ( *it )->n );
      }
      else
      {
        s += '[';
        s += std::to_string( ( *it )->n );
        s += ']';
      }
    }
    return s;
  }

  // depth = number of Lua tables currently open; the table about to be created is one more
  static inline void check_depth( int depth, PathNode const * path )
  {
    if ( depth >= max_table_depth ) throw_runtime_error( "GenericContainer to Lua: containers nested deeper than {} levels at {}", max_table_depth, path_string( path ) );
  }

  static void push_complex( lua_State * L, complex_type const & c, int depth, PathNode const * path )
  {
    check_depth( depth, path );
    lua_createtable( L, 0, 2 );
    lua_pushnumber( L, c.real() );
    lua_setfield( L, -2, "re" );
    lua_pushnumber( L, c.imag() );
    lua_setfield( L, -2, "im" );
  }

  // matrix (column-major) -> array of rows
  template <class M, class Push> static void push_matrix( lua_State * L, M const & m, int depth, PathNode const * path, Push push )
  {
    check_depth( depth, path );
    std::size_t const nr = m.num_rows(), nc = m.num_cols();
    lua_createtable( L, table_size_hint( nr ), 0 );
    if ( nr > 0 ) check_depth( depth + 1, path );
    for ( std::size_t i = 0; i < nr; ++i )
    {
      need_stack( L, 4 );
      lua_createtable( L, table_size_hint( nc ), 0 );
      for ( std::size_t j = 0; j < nc; ++j )
      {
        push( L, m( i, j ), depth + 2, path );
        lua_rawseti( L, -2, lua_Integer( j + 1 ) );
      }
      lua_rawseti( L, -2, lua_Integer( i + 1 ) );
    }
  }

  // Pushes exactly one value on the stack. depth = number of Lua tables open.
  static void GC_to_lua( lua_State * L, GenericContainer const & gc, int depth, PathNode const * path )
  {
    need_stack( L, 6 );
    GC_type const tp = gc.get_type();
    switch ( tp )
    {
      case GC_type::NOTYPE:
      case GC_type::POINTER:
      case GC_type::VEC_POINTER:
        throw_runtime_error( "GenericContainer to Lua: the element at {} has type '{}', which cannot be represented in Lua", path_string( path ), to_string( tp ) );
      case GC_type::BOOL: lua_pushboolean( L, gc.get_bool() ? 1 : 0 ); break;
      case GC_type::INTEGER: lua_pushinteger( L, lua_Integer( gc.get_int() ) ); break;
      case GC_type::LONG: lua_pushinteger( L, lua_Integer( gc.get_long() ) ); break;
      case GC_type::REAL: lua_pushnumber( L, gc.get_real() ); break;
      case GC_type::STRING:
      {
        string_type const & s = gc.get_string();
        lua_pushlstring( L, s.data(), s.size() );
      }
      break;
      case GC_type::VEC_BOOL:
      {
        check_depth( depth, path );
        vec_bool_type const & vb = gc.get_vec_bool();
        lua_createtable( L, table_size_hint( vb.size() ), 0 );
        for ( std::size_t i = 0; i < vb.size(); ++i )
        {
          lua_pushboolean( L, vb[i] ? 1 : 0 );
          lua_rawseti( L, -2, lua_Integer( i + 1 ) );
        }
      }
      break;
      case GC_type::VEC_INTEGER:
      {
        check_depth( depth, path );
        vec_int_type const & vi = gc.get_vec_int();
        lua_createtable( L, table_size_hint( vi.size() ), 0 );
        for ( std::size_t i = 0; i < vi.size(); ++i )
        {
          lua_pushinteger( L, lua_Integer( vi[i] ) );
          lua_rawseti( L, -2, lua_Integer( i + 1 ) );
        }
      }
      break;
      case GC_type::VEC_LONG:
      {
        check_depth( depth, path );
        vec_long_type const & vi = gc.get_vec_long();
        lua_createtable( L, table_size_hint( vi.size() ), 0 );
        for ( std::size_t i = 0; i < vi.size(); ++i )
        {
          lua_pushinteger( L, lua_Integer( vi[i] ) );
          lua_rawseti( L, -2, lua_Integer( i + 1 ) );
        }
      }
      break;
      case GC_type::VEC_REAL:
      {
        check_depth( depth, path );
        vec_real_type const & vr = gc.get_vec_real();
        lua_createtable( L, table_size_hint( vr.size() ), 0 );
        for ( std::size_t i = 0; i < vr.size(); ++i )
        {
          lua_pushnumber( L, vr[i] );
          lua_rawseti( L, -2, lua_Integer( i + 1 ) );
        }
      }
      break;
      case GC_type::VEC_STRING:
      {
        check_depth( depth, path );
        vec_string_type const & vs = gc.get_vec_string();
        lua_createtable( L, table_size_hint( vs.size() ), 0 );
        for ( std::size_t i = 0; i < vs.size(); ++i )
        {
          lua_pushlstring( L, vs[i].data(), vs[i].size() );
          lua_rawseti( L, -2, lua_Integer( i + 1 ) );
        }
      }
      break;
      case GC_type::VECTOR:
      {
        check_depth( depth, path );
        vector_type const & v = gc.get_vector();
        lua_createtable( L, table_size_hint( v.size() ), 0 );
        for ( std::size_t i = 0; i < v.size(); ++i )
        {
          PathNode const here{ path, nullptr, i };
          GC_to_lua( L, v[i], depth + 1, &here );
          lua_rawseti( L, -2, lua_Integer( i + 1 ) );
        }
      }
      break;
      case GC_type::MAP:
      {
        check_depth( depth, path );
        map_type const & m = gc.get_map();
        lua_createtable( L, 0, table_size_hint( m.size() ) );
        for ( map_type::const_iterator it = m.begin(); it != m.end(); ++it )
        {
          PathNode const here{ path, it->first.data(), it->first.size() };
          lua_pushlstring( L, it->first.data(), it->first.size() );
          GC_to_lua( L, it->second, depth + 1, &here );
          lua_rawset( L, -3 );
        }
      }
      break;
      case GC_type::COMPLEX: push_complex( L, gc.get_complex(), depth, path ); break;
      case GC_type::VEC_COMPLEX:
      {
        check_depth( depth, path );
        vec_complex_type const & vc = gc.get_vec_complex();
        lua_createtable( L, table_size_hint( vc.size() ), 0 );
        for ( std::size_t i = 0; i < vc.size(); ++i )
        {
          PathNode const here{ path, nullptr, i };
          push_complex( L, vc[i], depth + 1, &here );
          lua_rawseti( L, -2, lua_Integer( i + 1 ) );
        }
      }
      break;
      case GC_type::MAT_INTEGER:
        push_matrix( L, gc.get_mat_int(), depth, path, []( lua_State * S, int_type v, int, PathNode const * ) { lua_pushinteger( S, lua_Integer( v ) ); } );
        break;
      case GC_type::MAT_LONG:
        push_matrix( L, gc.get_mat_long(), depth, path, []( lua_State * S, long_type v, int, PathNode const * ) { lua_pushinteger( S, lua_Integer( v ) ); } );
        break;
      case GC_type::MAT_REAL:
        push_matrix( L, gc.get_mat_real(), depth, path, []( lua_State * S, real_type v, int, PathNode const * ) { lua_pushnumber( S, v ); } );
        break;
      case GC_type::MAT_COMPLEX: push_matrix( L, gc.get_mat_complex(), depth, path, &push_complex ); break;
    }
  }

  // Top-level entry: a NOTYPE value is nil (it clears a global); nested ones are errors.
  static void push_GC( lua_State * L, GenericContainer const & gc )
  {
    if ( gc.get_type() == GC_type::NOTYPE )
    {
      need_stack( L, 1 );
      lua_pushnil( L );
    }
    else
    {
      GC_to_lua( L, gc, 0, nullptr );
    }
  }

  /*
  //   _                ___       _                           _
  //  | |   _   _  __ _|_ _|_ __ | |_ ___ _ __ _ __  _ __ ___| |_ ___ _ __
  //  | |  | | | |/ _` || || '_ \| __/ _ \ '__| '_ \| '__/ _ \ __/ _ \ '__|
  //  | |__| |_| | (_| || || | | | ||  __/ |  | |_) | | |  __/ ||  __/ |
  //  |_____\__,_|\__,_|___|_| |_|\__\___|_|  | .__/|_|  \___|\__\___|_|
  //                                          |_|
  */

  static int open_libs_cfunction( lua_State * L )
  {
    luaL_openlibs( L );
    return 0;
  }

  LuaInterpreter::LuaInterpreter()
  {
    lua_State * L = luaL_newstate();  // opens Lua
    GC_assert( L != nullptr, "LuaInterpreter::LuaInterpreter() lua_State invalid!" );
    // luaL_openlibs allocates: run it protected (an error outside lua_pcall is a panic -> abort)
    lua_pushcfunction( L, &open_libs_cfunction );
    if ( lua_pcall( L, 0, 0, 0 ) != LUA_OK )
    {
      lua_close( L );
      throw_runtime_error( "LuaInterpreter::LuaInterpreter() cannot open the Lua standard libraries (out of memory?)" );
    }
    void_L = L;
  }

  // -----------------------------------------------------------------------------

  LuaInterpreter::LuaInterpreter( LuaInterpreter && rhs ) noexcept : void_L( rhs.void_L ) { rhs.void_L = nullptr; }

  // -----------------------------------------------------------------------------

  LuaInterpreter & LuaInterpreter::operator=( LuaInterpreter && rhs ) noexcept
  {
    if ( this != &rhs )
    {
      if ( void_L != nullptr ) lua_close( static_cast<lua_State *>( void_L ) );
      void_L     = rhs.void_L;
      rhs.void_L = nullptr;
    }
    return *this;
  }

  // -----------------------------------------------------------------------------

  LuaInterpreter::~LuaInterpreter()
  {
    // void_L is null only after having been moved from
    if ( void_L != nullptr ) lua_close( static_cast<lua_State *>( void_L ) );
    void_L = nullptr;
  }

  // -----------------------------------------------------------------------------

  void LuaInterpreter::do_file( char const filename[] )
  {
    lua_State * L = static_cast<lua_State *>( void_L );
    GC_assert( L != nullptr, "LuaInterpreter::do_file('{}')\nlua_State invalid!", filename );
    StackGuard guard( L );
    run_protected(
      L,
      [&]( lua_State * S )
      {
        int status = luaL_loadfile( S, filename );
        if ( status == LUA_OK ) status = pcall_traceback( S, 0, 0 );
        if ( status != LUA_OK )
        {
          char const * msg = lua_tostring( S, -1 );
          GC_assert( false, "In LuaInterpreter::do_file('{}')\n{}", filename, msg != nullptr ? msg : "(error object is not a string)" );
        }
      } );
  }

  // -----------------------------------------------------------------------------

  void LuaInterpreter::execute( char const cmd[] )
  {
    lua_State * L = static_cast<lua_State *>( void_L );
    GC_assert( L != nullptr, "LuaInterpreter::execute('{}')\nlua_State invalid!", cmd );
    StackGuard guard( L );
    run_protected(
      L,
      [&]( lua_State * S )
      {
        int status = luaL_loadbuffer( S, cmd, strlen( cmd ), "line" );
        if ( status == LUA_OK ) status = pcall_traceback( S, 0, 0 );
        if ( status != LUA_OK )
        {
          char const * msg = lua_tostring( S, -1 );
          GC_assert( false, "In LuaInterpreter::execute('{}')\ncannot run the command: {}", cmd, msg != nullptr ? msg : "(error object is not a string)" );
        }
      } );
  }

  // -----------------------------------------------------------------------------

  void LuaInterpreter::call( GenericContainer const & fun_io, GenericContainer & res )
  {
    lua_State * L = static_cast<lua_State *>( void_L );
    GC_assert( L != nullptr, "LuaInterpreter::call(...) lua_State invalid!" );
    StackGuard guard( L );

    // args must be of type MAP
    string_type const        fname_str{ fun_io( "function" ).get_string() };
    string_view              fname = fname_str;
    GenericContainer const & args  = fun_io( "args" );

    GenericContainer tmp;  // owned here: survives (and is destroyed normally) whatever happens inside Lua
    run_protected(
      L,
      [&]( lua_State * S )
      {
        need_stack( S, 4 );
        lua_getglobal( S, fname_str.c_str() );  // function to be called
        GC_assert( lua_isfunction( S, -1 ), "GenericContainer: global `{}' is not a function (it is a {})", fname, luaL_typename( S, -1 ) );
        push_GC( S, args );

        /* do the call (1 arguments, 1 result) */
        int const status = pcall_traceback( S, 1, 1 );
        if ( status != LUA_OK )
        {
          char const * msg = lua_tostring( S, -1 );
          GC_assert( false, "GenericContainer: error running function `{}'\n{}", fname, msg != nullptr ? msg : "(error object is not a string)" );
        }

        /* retrieve result: nil is NOTYPE, a type without counterpart is an error (as in global_to_GC) */
        int const t = lua_type( S, -1 );
        GC_assert( t == LUA_TNIL || convertible_type( t ), "GenericContainer: function `{}' returned a {} value, which cannot be converted", fname, luaL_typename( S, -1 ) );
        ConvCtx cx;
        if ( t != LUA_TNIL ) lua_value_to_GC( S, -1, tmp, 0, cx );
      } );
    res = std::move( tmp );
  }

  // -----------------------------------------------------------------------------

  void Lua_global_to_GC( void * void_L, char const * global_var, GenericContainer & gc )
  {
    lua_State * L = static_cast<lua_State *>( void_L );
    GC_assert( L != nullptr, "LuaInterpreter::global_to_GC(...) lua_State invalid!" );
    GC_assert( global_var != nullptr, "LuaInterpreter::global_to_GC(...) null variable name" );
    StackGuard       guard( L );
    GenericContainer tmp;
    run_protected(
      L,
      [&]( lua_State * S )
      {
        lua_getglobal( S, global_var );  // may run _G's __index: protected
        GC_assert( !lua_isnil( S, -1 ), "LuaInterpreter::global_to_GC(...) cannot find global variable: '{}'", global_var );
        GC_assert( convertible_type( lua_type( S, -1 ) ), "LuaInterpreter::global_to_GC(...) global variable '{}' cannot be converted!", global_var );
        ConvCtx cx;
        lua_value_to_GC( S, -1, tmp, 0, cx );
      } );
    gc = std::move( tmp );
  }

  // -----------------------------------------------------------------------------

  void Lua_GC_to_global( void * void_L, GenericContainer const & gc, char const * global_var )
  {
    lua_State * L = static_cast<lua_State *>( void_L );
    GC_assert( L != nullptr, "LuaInterpreter::GC_to_global(...) lua_State invalid!" );
    GC_assert( global_var != nullptr, "LuaInterpreter::GC_to_global(...) null variable name" );
    StackGuard guard( L );
    run_protected(
      L,
      [&]( lua_State * S )
      {
        push_GC( S, gc );
        lua_setglobal( S, global_var );  // may run _G's __newindex: protected
      } );
  }

}  // namespace GC_namespace

#endif

//
// EOF: GenericContainerInterface_lua.cc
//
