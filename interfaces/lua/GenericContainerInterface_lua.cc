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

#include <climits>
#include <format>
#include <limits>
#include <string>
#include <string_view>
#include <utility>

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

  static_assert( sizeof( lua_Integer ) <= sizeof( long_type ), "lua_Integer must fit in GC long_type" );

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
  //    not numbers or strings raise an error.
  //
  // Every entry point records lua_gettop() on entry and restores it on every
  // exit, exceptions included (StackGuard).
  //

  static constexpr int max_table_depth = 200;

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
  //   _                _           ____  ____
  //  | |_   _  __ _   | |_ ___    / ___|/ ___|
  //  | | | | |/ _` |  | __/ _ \  | |  _| |
  //  | | |_| | (_| |  | || (_) | | |_| | |___
  //  |_|\__,_|\__,_|___\__\___/___\____|\____|
  //               |_____|    |_____|
  */

  static void lua_table_to_GC( lua_State * L, int tidx, GenericContainer & gc, int depth );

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
  static bool lua_value_to_GC( lua_State * L, int idx, GenericContainer & gc, int depth )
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
      case LUA_TTABLE: lua_table_to_GC( L, idx, gc, depth + 1 ); return true;
      default: return false;
    }
  }

  static void lua_array_to_GC( lua_State * L, int tidx, std::size_t n, GenericContainer & gc, int depth )
  {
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
        lua_value_to_GC( L, -1, v[i], depth );  // unsupported -> element left empty
        lua_pop( L, 1 );
      }
    }
  }

  static void lua_map_to_GC( lua_State * L, int tidx, GenericContainer & gc, int depth )
  {
    map_type & m = gc.set_map();
    lua_pushnil( L );  // first key
    while ( lua_next( L, tidx ) != 0 )
    {
      // key at -2, value at -1. Never call lua_tolstring on a numeric key:
      // it would convert the key in place and confuse lua_next.
      string key;
      switch ( lua_type( L, -2 ) )
      {
        case LUA_TSTRING:
        {
          std::size_t  len;
          char const * s = lua_tolstring( L, -2, &len );
          key.assign( s, len );
        }
        break;
        case LUA_TNUMBER:
          if ( lua_isinteger( L, -2 ) )
            key = std::to_string( static_cast<long long>( lua_tointeger( L, -2 ) ) );
          else
            key = std::format( "{}", double( lua_tonumber( L, -2 ) ) );
          break;
        default: GC_assert( false, "Lua table to GenericContainer: key of type '{}' is not supported", luaL_typename( L, -2 ) );
      }
      if ( convertible_type( lua_type( L, -1 ) ) )
      {
        auto const res = m.try_emplace( key );
        GC_assert( res.second, "Lua table to GenericContainer: duplicate key '{}' after conversion to text", key );
        lua_value_to_GC( L, -1, res.first->second, depth );
      }
      lua_pop( L, 1 );  // removes `value'; keeps `key' for next iteration
    }
  }

  // table at index tidx
  static void lua_table_to_GC( lua_State * L, int tidx, GenericContainer & gc, int depth )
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
      lua_array_to_GC( L, tidx, n, gc, depth );
    else
      lua_map_to_GC( L, tidx, gc, depth );
  }

  // value on top of the stack
  static void lua_to_GC( lua_State * L, GenericContainer & gc )
  {
    StackGuard       guard( L );
    GenericContainer tmp;
    lua_value_to_GC( L, -1, tmp, 0 );
    gc = std::move( tmp );
  }

  /*
  //    ____  ____    _           _
  //   / ___|/ ___|  | |_ ___    | |_   _  __ _
  //  | |  _| |      | __/ _ \   | | | | |/ _` |
  //  | |_| | |___   | || (_) |  | | |_| | (_| |
  //   \____|\____|___\__\___/___|_|\__,_|\__,_|
  //             |_____|    |_____|
  */

  // Pushes exactly one value on the stack.
  static void GC_to_lua( lua_State * L, GenericContainer const & gc )
  {
    need_stack( L, 6 );
    switch ( gc.get_type() )
    {
      case GC_type::NOTYPE: lua_pushnil( L ); break;
      case GC_type::POINTER: lua_pushnil( L ); break;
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
      case GC_type::VEC_POINTER: lua_pushnil( L ); break;
      case GC_type::VEC_BOOL:
      {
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
        vector_type const & v = gc.get_vector();
        lua_createtable( L, table_size_hint( v.size() ), 0 );
        for ( std::size_t i = 0; i < v.size(); ++i )
        {
          GC_to_lua( L, v[i] );
          lua_rawseti( L, -2, lua_Integer( i + 1 ) );
        }
      }
      break;
      case GC_type::MAP:
      {
        map_type const & m = gc.get_map();
        lua_createtable( L, 0, table_size_hint( m.size() ) );
        for ( map_type::const_iterator it = m.begin(); it != m.end(); ++it )
        {
          lua_pushlstring( L, it->first.data(), it->first.size() );
          GC_to_lua( L, it->second );
          lua_settable( L, -3 );
        }
      }
      break;
      case GC_type::COMPLEX:
      case GC_type::VEC_COMPLEX:
      case GC_type::MAT_INTEGER:
      case GC_type::MAT_LONG:
      case GC_type::MAT_REAL:
      case GC_type::MAT_COMPLEX:
        // default:
        lua_pushnil( L );
        break;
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

  LuaInterpreter::LuaInterpreter()
  {
    lua_State *& L = *( reinterpret_cast<lua_State **>( &void_L ) );
    L              = luaL_newstate();  // opens Lua
    GC_assert( L != nullptr, "LuaInterpreter::LuaInterpreter() lua_State invalid!" );
    luaL_openlibs( L );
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
    int        status = luaL_loadfile( L, filename );
    if ( status == LUA_OK ) status = lua_pcall( L, 0, 0, 0 );
    if ( status != LUA_OK )
    {
      char const * msg = lua_tostring( L, -1 );
      GC_assert( false, "In LuaInterpreter::do_file('{}')\n{}", filename, msg != nullptr ? msg : "(error object is not a string)" );
    }
  }

  // -----------------------------------------------------------------------------

  void LuaInterpreter::execute( char const cmd[] )
  {
    lua_State * L = static_cast<lua_State *>( void_L );
    GC_assert( L != nullptr, "LuaInterpreter::execute('{}')\nlua_State invalid!", cmd );
    StackGuard guard( L );
    int        status = luaL_loadbuffer( L, cmd, strlen( cmd ), "line" );
    if ( status == LUA_OK ) status = lua_pcall( L, 0, 0, 0 );
    if ( status != LUA_OK )
    {
      char const * msg = lua_tostring( L, -1 );
      GC_assert( false, "In LuaInterpreter::execute('{}')\ncannot run the command: {}", cmd, msg != nullptr ? msg : "(error object is not a string)" );
    }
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

    // push functions and arguments
    lua_getglobal( L, fname_str.c_str() );  // function to be called
    GC_to_lua( L, args );

    /* do the call (1 arguments, 1 result) */
    int const status = lua_pcall( L, 1, 1, 0 );
    if ( status != LUA_OK )
    {
      char const * msg = lua_tostring( L, -1 );
      GC_assert( false, "GenericContainer: error running function `{}'\n{}", fname, msg != nullptr ? msg : "(error object is not a string)" );
    }

    /* retrieve result */
    lua_to_GC( L, res );
  }

  // -----------------------------------------------------------------------------

  void Lua_global_to_GC( void * void_L, char const * global_var, GenericContainer & gc )
  {
    lua_State * L = static_cast<lua_State *>( void_L );
    GC_assert( L != nullptr, "LuaInterpreter::global_to_GC(...) lua_State invalid!" );
    StackGuard guard( L );

    lua_getglobal( L, global_var );
    GC_assert(
      !lua_isnil( L, -1 ),
      "LuaInterpreter::global_to_GC(...) cannot find global variable: '{}'", global_var );
    GC_assert(
      convertible_type( lua_type( L, -1 ) ),
      "LuaInterpreter::global_to_GC(...) global variable '{}' cannot be converted!", global_var );

    GenericContainer tmp;
    lua_value_to_GC( L, -1, tmp, 0 );
    gc = std::move( tmp );
  }

  // -----------------------------------------------------------------------------

  void Lua_GC_to_global( void * void_L, GenericContainer const & gc, char const * global_var )
  {
    lua_State * L = static_cast<lua_State *>( void_L );
    GC_assert( L != nullptr, "LuaInterpreter::GC_to_global(...) lua_State invalid!" );
    StackGuard guard( L );
    GC_to_lua( L, gc );
    lua_setglobal( L, global_var );
  }

  // -----------------------------------------------------------------------------

  // -----------------------------------------------------------------------------
  extern "C" int pmain( lua_State * L );

  extern int report( lua_State * L, int status );

}  // namespace GC_namespace

#endif

//
// EOF: GenericContainerInterface_lua.cc
//
