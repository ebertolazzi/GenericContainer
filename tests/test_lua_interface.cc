/*--------------------------------------------------------------------------*\
 |  Tests of the Lua bridge (GenericContainerInterface_lua): GC <-> Lua     |
 |  round trips, table -> GC classification, integer/float fidelity, Lua    |
 |  stack balance, LuaInterpreter ownership (move only).                    |
 |  Compiled only when GENERIC_CONTAINER_ENABLE_LUA is ON.                  |
\*--------------------------------------------------------------------------*/

#ifdef GENERIC_CONTAINER_TEST_HAS_LUA

#include "gc_test_utils.hh"

#include "GenericContainer/GenericContainerInterface_lua.hh"

#include <catch2/catch_test_macros.hpp>

extern "C"
{
#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"
}

#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>

using namespace GC_namespace;
using gc_test::gc_equal;

namespace
{
  // The lua_State owned by a LuaInterpreter (its only data member).
  lua_State * state_of( LuaInterpreter & lua )
  {
    static_assert( sizeof( LuaInterpreter ) == sizeof( void * ) );
    void * p;
    std::memcpy( &p, &lua, sizeof p );
    return static_cast<lua_State *>( p );
  }

  struct RawState
  {
    lua_State * L;
    RawState() : L( luaL_newstate() ) { luaL_openlibs( L ); }
    ~RawState() { lua_close( L ); }
    RawState( RawState const & )             = delete;
    RawState & operator=( RawState const & ) = delete;
  };

  // Run Lua code that must succeed.
  void run( LuaInterpreter & lua, char const * code ) { REQUIRE_NOTHROW( lua.execute( code ) ); }

  GenericContainer fetch( LuaInterpreter & lua, char const * name )
  {
    GenericContainer gc;
    lua.global_to_GC( name, gc );
    return gc;
  }

  GenericContainer round_trip( GenericContainer const & src )
  {
    LuaInterpreter lua;
    lua.GC_to_global( src, "rt" );
    return fetch( lua, "rt" );
  }

  GenericContainer make_vec_bool( std::initializer_list<bool> l )
  {
    GenericContainer gc;
    auto &           v = gc.set_vec_bool( l.size() );
    std::size_t      i = 0;
    for ( bool b : l ) v[i++] = b;
    return gc;
  }
}  // namespace

// ---------------------------------------------------------------------------
// GC -> Lua -> GC
// ---------------------------------------------------------------------------

TEST_CASE( "lua: scalar round trips", "[lua][roundtrip]" )
{
  SECTION( "bool" )
  {
    GenericContainer a;
    a.set_bool( true );
    GenericContainer b;
    b.set_bool( false );
    REQUIRE( gc_equal( round_trip( a ), a ) );
    REQUIRE( gc_equal( round_trip( b ), b ) );
  }
  SECTION( "int" )
  {
    for ( int_type v : { 0, 1, -1, 123456, std::numeric_limits<int_type>::min(), std::numeric_limits<int_type>::max() } )
    {
      GenericContainer a;
      a.set_int( v );
      GenericContainer r = round_trip( a );
      REQUIRE( r.get_type() == GC_type::INTEGER );
      REQUIRE( r.get_int() == v );
    }
  }
  SECTION( "long outside int32" )
  {
    for ( long_type v : { long_type( 1 ) << 31,
                          -( long_type( 1 ) << 31 ) - 1,
                          ( long_type( 1 ) << 53 ) + 1,
                          std::numeric_limits<long_type>::max(),
                          std::numeric_limits<long_type>::min() } )
    {
      GenericContainer a;
      a.set_long( v );
      GenericContainer r = round_trip( a );
      REQUIRE( r.get_type() == GC_type::LONG );
      REQUIRE( r.get_long() == v );
    }
  }
  SECTION( "long that fits int32 comes back as INTEGER" )
  {
    GenericContainer a;
    a.set_long( 42 );
    GenericContainer r = round_trip( a );
    REQUIRE( r.get_type() == GC_type::INTEGER );
    REQUIRE( r.get_int() == 42 );
  }
  SECTION( "real" )
  {
    for ( real_type v : { 0.0, 1.5, -2.25, 3.0, 1e300, 5e-324, 9223372036854775808.0, 1e19 } )
    {
      GenericContainer a;
      a.set_real( v );
      GenericContainer r = round_trip( a );
      REQUIRE( r.get_type() == GC_type::REAL );
      REQUIRE( r.get_real() == v );
    }
    GenericContainer a;
    a.set_real( std::numeric_limits<real_type>::infinity() );
    REQUIRE( round_trip( a ).get_real() == std::numeric_limits<real_type>::infinity() );
    a.set_real( std::numeric_limits<real_type>::quiet_NaN() );
    REQUIRE( std::isnan( round_trip( a ).get_real() ) );
  }
  SECTION( "string, with embedded zero and empty" )
  {
    GenericContainer a;
    a.set_string( std::string( "ab\0cd", 5 ) );
    GenericContainer r = round_trip( a );
    REQUIRE( r.get_string() == std::string( "ab\0cd", 5 ) );
    a.set_string( "" );
    REQUIRE( round_trip( a ).get_string().empty() );
  }
}

TEST_CASE( "lua: vector round trips", "[lua][roundtrip]" )
{
  SECTION( "VEC_BOOL" )
  {
    GenericContainer a = make_vec_bool( { true, false, false, true } );
    GenericContainer r = round_trip( a );
    REQUIRE( r.get_type() == GC_type::VEC_BOOL );
    REQUIRE( gc_equal( r, a ) );
  }
  SECTION( "VEC_INTEGER" )
  {
    GenericContainer a;
    auto &           v = a.set_vec_int( 4 );
    v[0] = 1; v[1] = -7; v[2] = std::numeric_limits<int_type>::max(); v[3] = std::numeric_limits<int_type>::min();
    GenericContainer r = round_trip( a );
    REQUIRE( r.get_type() == GC_type::VEC_INTEGER );
    REQUIRE( gc_equal( r, a ) );
  }
  SECTION( "VEC_LONG with values outside int32" )
  {
    GenericContainer a;
    auto &           v = a.set_vec_long( 4 );
    v[0] = 1; v[1] = ( long_type( 1 ) << 53 ) + 1; v[2] = std::numeric_limits<long_type>::max(); v[3] = std::numeric_limits<long_type>::min();
    GenericContainer r = round_trip( a );
    REQUIRE( r.get_type() == GC_type::VEC_LONG );
    REQUIRE( gc_equal( r, a ) );
  }
  SECTION( "VEC_REAL" )
  {
    GenericContainer a;
    auto &           v = a.set_vec_real( 4 );
    v[0] = 1.5; v[1] = 2.0; v[2] = -0.125; v[3] = 1e-300;
    GenericContainer r = round_trip( a );
    REQUIRE( r.get_type() == GC_type::VEC_REAL );
    REQUIRE( gc_equal( r, a ) );
  }
  SECTION( "VEC_STRING" )
  {
    GenericContainer a;
    auto &           v = a.set_vec_string( 3 );
    v[0] = "alpha"; v[1] = ""; v[2] = std::string( "x\0y", 3 );
    GenericContainer r = round_trip( a );
    REQUIRE( r.get_type() == GC_type::VEC_STRING );
    REQUIRE( gc_equal( r, a ) );
  }
  SECTION( "generic VECTOR with mixed content" )
  {
    GenericContainer a;
    a.set_vector( 4 );
    a[0].set_int( 1 );
    a[1].set_string( "two" );
    a[2].set_bool( true );
    a[3].set_real( 4.5 );
    GenericContainer r = round_trip( a );
    REQUIRE( r.get_type() == GC_type::VECTOR );
    REQUIRE( gc_equal( r, a ) );
  }
  SECTION( "empty vectors come back as an empty MAP (documented)" )
  {
    GenericContainer a;
    a.set_vec_real( 0 );
    GenericContainer r = round_trip( a );
    REQUIRE( r.get_type() == GC_type::MAP );
    REQUIRE( r.get_map().empty() );
  }
}

TEST_CASE( "lua: VEC_BOOL inside a map, inside a vector, at top level", "[lua][roundtrip][vecbool]" )
{
  SECTION( "inside a map" )
  {
    GenericContainer a;
    a.set_map();
    a["flags"] = make_vec_bool( { true, false, true } );
    a["after"].set_int( 5 );
    a["name"].set_string( "n" );
    GenericContainer r = round_trip( a );
    REQUIRE( r.get_type() == GC_type::MAP );
    REQUIRE( r.get_map().size() == 3 );
    REQUIRE( r["flags"].get_type() == GC_type::VEC_BOOL );
    REQUIRE( gc_equal( r["flags"], a["flags"] ) );
    REQUIRE( r["after"].get_int() == 5 );
    REQUIRE( r["name"].get_string() == "n" );
  }
  SECTION( "inside a vector" )
  {
    GenericContainer a;
    a.set_vector( 3 );
    a[0].set_int( 1 );
    a[1] = make_vec_bool( { false, true } );
    a[2].set_string( "tail" );
    GenericContainer r = round_trip( a );
    REQUIRE( r.get_type() == GC_type::VECTOR );
    REQUIRE( r.get_vector().size() == 3 );
    REQUIRE( r[0].get_int() == 1 );
    REQUIRE( r[1].get_type() == GC_type::VEC_BOOL );
    REQUIRE( gc_equal( r[1], a[1] ) );
    REQUIRE( r[2].get_string() == "tail" );
  }
  SECTION( "at top level leaves a table, not nil, and a single stack slot" )
  {
    LuaInterpreter lua;
    GenericContainer a = make_vec_bool( { true, true, false } );
    lua.GC_to_global( a, "tb" );
    run( lua, "assert(type(tb) == 'table' and #tb == 3 and tb[1] == true and tb[3] == false)" );
    REQUIRE( gc_equal( fetch( lua, "tb" ), a ) );
  }
  SECTION( "the Lua side sees the right structure" )
  {
    LuaInterpreter lua;
    GenericContainer a;
    a.set_map();
    a["flags"] = make_vec_bool( { true, false } );
    a["n"].set_int( 3 );
    lua.GC_to_global( a, "m" );
    run( lua, "assert(type(m.flags) == 'table' and #m.flags == 2 and m.n == 3)" );
  }
}

TEST_CASE( "lua: nested map round trip", "[lua][roundtrip]" )
{
  GenericContainer a;
  a.set_map();
  a["i"].set_int( 3 );
  a["s"].set_string( "str" );
  a["inner"].set_map();
  a["inner"]["x"].set_real( 0.5 );
  a["inner"]["v"].set_vec_int( 2 );
  a["inner"]["v"].get_vec_int()[0] = 10;
  a["inner"]["v"].get_vec_int()[1] = 20;
  REQUIRE( gc_equal( round_trip( a ), a ) );
}

TEST_CASE( "lua: types without a Lua counterpart become nil", "[lua][roundtrip]" )
{
  LuaInterpreter   lua;
  GenericContainer a;
  a.set_complex( complex_type( 1.0, 2.0 ) );
  lua.GC_to_global( a, "c" );
  run( lua, "assert(c == nil)" );
  GenericContainer r;
  REQUIRE_THROWS( lua.global_to_GC( "c", r ) );
}

// ---------------------------------------------------------------------------
// Lua table -> GC classification
// ---------------------------------------------------------------------------

TEST_CASE( "lua: tables with keys 1..n become vectors", "[lua][table]" )
{
  LuaInterpreter lua;
  run( lua,
       "tb = {true, false}\n"
       "ti = {1, 2, 3}\n"
       "tl = {1, 2^40 | 0}\n"
       "tr = {1.5, 2.5}\n"
       "tm = {1, 2.5, 3}\n"
       "ts = {'a', 'b'}\n"
       "tx = {1, true}\n"
       "ty = {'a', 1, {1, 2}}\n"
       "tz = {[2] = 'b', [1] = 'a'}\n" );
  SECTION( "typed" )
  {
    REQUIRE( fetch( lua, "tb" ).get_type() == GC_type::VEC_BOOL );
    REQUIRE( fetch( lua, "ti" ).get_type() == GC_type::VEC_INTEGER );
    GenericContainer l = fetch( lua, "tl" );
    REQUIRE( l.get_type() == GC_type::VEC_LONG );
    REQUIRE( l.get_vec_long()[1] == ( long_type( 1 ) << 40 ) );
    REQUIRE( fetch( lua, "tr" ).get_type() == GC_type::VEC_REAL );
    REQUIRE( fetch( lua, "ts" ).get_type() == GC_type::VEC_STRING );
    REQUIRE( fetch( lua, "tz" ).get_type() == GC_type::VEC_STRING );
  }
  SECTION( "integers and floats mixed give VEC_REAL" )
  {
    GenericContainer m = fetch( lua, "tm" );
    REQUIRE( m.get_type() == GC_type::VEC_REAL );
    REQUIRE( m.get_vec_real()[0] == 1.0 );
    REQUIRE( m.get_vec_real()[1] == 2.5 );
    REQUIRE( m.get_vec_real()[2] == 3.0 );
  }
  SECTION( "mixed element types give a generic VECTOR and do not throw" )
  {
    GenericContainer x;
    REQUIRE_NOTHROW( lua.global_to_GC( "tx", x ) );
    REQUIRE( x.get_type() == GC_type::VECTOR );
    REQUIRE( x[0].get_type() == GC_type::INTEGER );
    REQUIRE( x[0].get_int() == 1 );
    REQUIRE( x[1].get_type() == GC_type::BOOL );
    REQUIRE( x[1].get_bool() == true );
    GenericContainer y = fetch( lua, "ty" );
    REQUIRE( y.get_type() == GC_type::VECTOR );
    REQUIRE( y.get_vector().size() == 3 );
    REQUIRE( y[0].get_string() == "a" );
    REQUIRE( y[1].get_int() == 1 );
    REQUIRE( y[2].get_type() == GC_type::VEC_INTEGER );
  }
}

TEST_CASE( "lua: tables that are not exactly 1..n become maps", "[lua][table]" )
{
  LuaInterpreter lua;

  SECTION( "array part plus string key keeps everything" )
  {
    run( lua, "t = {10, 20, x = 3}" );
    GenericContainer r = fetch( lua, "t" );
    REQUIRE( r.get_type() == GC_type::MAP );
    REQUIRE( r.get_map().size() == 3 );
    REQUIRE( r["1"].get_int() == 10 );
    REQUIRE( r["2"].get_int() == 20 );
    REQUIRE( r["x"].get_int() == 3 );
  }
  SECTION( "holes" )
  {
    run( lua, "t = {[1] = 1, [3] = 3}" );
    GenericContainer r = fetch( lua, "t" );
    REQUIRE( r.get_type() == GC_type::MAP );
    REQUIRE( r.get_map().size() == 2 );
    REQUIRE( r["1"].get_int() == 1 );
    REQUIRE( r["3"].get_int() == 3 );
  }
  SECTION( "key 0 and negative keys: no giant resize, nothing lost" )
  {
    run( lua, "t = {[0] = 'z', 'a', 'b', [-5] = 'n'}" );
    GenericContainer r = fetch( lua, "t" );
    REQUIRE( r.get_type() == GC_type::MAP );
    REQUIRE( r.get_map().size() == 4 );
    REQUIRE( r["0"].get_string() == "z" );
    REQUIRE( r["1"].get_string() == "a" );
    REQUIRE( r["2"].get_string() == "b" );
    REQUIRE( r["-5"].get_string() == "n" );
  }
  SECTION( "only key 0" )
  {
    run( lua, "t = {[0] = 7}" );
    GenericContainer r = fetch( lua, "t" );
    REQUIRE( r.get_type() == GC_type::MAP );
    REQUIRE( r["0"].get_int() == 7 );
  }
  SECTION( "non-integer numeric keys" )
  {
    run( lua, "t = {[1.5] = 'h', [2^53] = 'big'}" );
    GenericContainer r = fetch( lua, "t" );
    REQUIRE( r.get_type() == GC_type::MAP );
    REQUIRE( r.get_map().size() == 2 );
    REQUIRE( r["1.5"].get_string() == "h" );
  }
  SECTION( "empty table is an empty MAP" )
  {
    run( lua, "t = {}" );
    GenericContainer r = fetch( lua, "t" );
    REQUIRE( r.get_type() == GC_type::MAP );
    REQUIRE( r.get_map().empty() );
  }
  SECTION( "numeric key and its text form collide: error, not silent loss" )
  {
    run( lua, "t = {[1] = 'a', ['1'] = 'b'}" );
    GenericContainer r;
    REQUIRE_THROWS( lua.global_to_GC( "t", r ) );
  }
  SECTION( "unsupported key type is an error" )
  {
    run( lua, "t = {[true] = 1}" );
    GenericContainer r;
    REQUIRE_THROWS( lua.global_to_GC( "t", r ) );
  }
  SECTION( "functions nested in tables are skipped (map) or empty (vector)" )
  {
    run( lua, "t = {a = 1, f = print}\nv = {1, print, 3}" );
    GenericContainer r = fetch( lua, "t" );
    REQUIRE( r.get_map().size() == 1 );
    REQUIRE( r["a"].get_int() == 1 );
    GenericContainer v = fetch( lua, "v" );
    REQUIRE( v.get_type() == GC_type::VECTOR );
    REQUIRE( v.get_vector().size() == 3 );
    REQUIRE( v[1].get_type() == GC_type::NOTYPE );
    REQUIRE( v[2].get_int() == 3 );
  }
  SECTION( "cyclic table throws instead of overflowing the C++ stack" )
  {
    run( lua, "t = {}; t.self = t" );
    GenericContainer r;
    REQUIRE_THROWS( lua.global_to_GC( "t", r ) );
    run( lua, "assert(t.self == t)" );  // the interpreter is still healthy
  }
  SECTION( "the original example table" )
  {
    run( lua,
         "DATA = { mesh_files = {'a','b'}, do_save = {true,true,false}, integers = {1,2,3},\n"
         "         reals = {1, 2.1, 3}, mu = 1.25e-6, regions = { {'toro', 1}, {'granny', 2} } }" );
    GenericContainer r = fetch( lua, "DATA" );
    REQUIRE( r["mesh_files"].get_vec_string().size() == 2 );
    REQUIRE( r["do_save"].get_vec_bool()[2] == false );
    REQUIRE( r["reals"].get_vec_real()[1] == 2.1 );
    REQUIRE( r["mu"].get_real() == 1.25e-6 );
    REQUIRE( r["regions"][1][0].get_string() == "granny" );
  }
}

// ---------------------------------------------------------------------------
// Integers versus floats
// ---------------------------------------------------------------------------

TEST_CASE( "lua: integers and floats keep their kind", "[lua][integer]" )
{
  LuaInterpreter lua;
  run( lua,
       "i_small = 3\n"
       "f_integral = 3.0\n"
       "i_int32max = 2147483647\n"
       "i_int32min = -2147483648\n"
       "i_above = 2147483648\n"
       "i_below = -2147483649\n"
       "i_53 = 9007199254740993\n"  // 2^53 + 1: not a double
       "i_max = math.maxinteger\n"
       "i_min = math.mininteger\n"
       "f_2_63 = 2^63\n"  // float 9.223372036854775808e18, outside int64
       "f_big = 1e300\n"
       "f_neg = -1e19\n" );

  SECTION( "scalars" )
  {
    GenericContainer r = fetch( lua, "i_small" );
    REQUIRE( r.get_type() == GC_type::INTEGER );
    REQUIRE( r.get_int() == 3 );
    r = fetch( lua, "f_integral" );
    REQUIRE( r.get_type() == GC_type::REAL );
    REQUIRE( r.get_real() == 3.0 );
    REQUIRE( fetch( lua, "i_int32max" ).get_type() == GC_type::INTEGER );
    REQUIRE( fetch( lua, "i_int32min" ).get_type() == GC_type::INTEGER );
    REQUIRE( fetch( lua, "i_int32min" ).get_int() == std::numeric_limits<int_type>::min() );
    REQUIRE( fetch( lua, "i_above" ).get_type() == GC_type::LONG );
    REQUIRE( fetch( lua, "i_above" ).get_long() == 2147483648LL );
    REQUIRE( fetch( lua, "i_below" ).get_type() == GC_type::LONG );
    REQUIRE( fetch( lua, "i_below" ).get_long() == -2147483649LL );
  }
  SECTION( "2^53+1 and the int64 extremes are preserved" )
  {
    REQUIRE( fetch( lua, "i_53" ).get_long() == 9007199254740993LL );
    REQUIRE( fetch( lua, "i_max" ).get_long() == std::numeric_limits<long_type>::max() );
    REQUIRE( fetch( lua, "i_min" ).get_long() == std::numeric_limits<long_type>::min() );
  }
  SECTION( "floats outside the int64 range stay REAL (no cast UB)" )
  {
    GenericContainer r = fetch( lua, "f_2_63" );
    REQUIRE( r.get_type() == GC_type::REAL );
    REQUIRE( r.get_real() == 9223372036854775808.0 );
    REQUIRE( fetch( lua, "f_big" ).get_type() == GC_type::REAL );
    REQUIRE( fetch( lua, "f_neg" ).get_type() == GC_type::REAL );
  }
  SECTION( "integers inside a map" )
  {
    run( lua, "m = {a = 2^53 | 0, b = 7, c = 7.0}" );
    GenericContainer r = fetch( lua, "m" );
    REQUIRE( r["a"].get_type() == GC_type::LONG );
    REQUIRE( r["a"].get_long() == ( long_type( 1 ) << 53 ) );
    REQUIRE( r["b"].get_type() == GC_type::INTEGER );
    REQUIRE( r["c"].get_type() == GC_type::REAL );
  }
  SECTION( "GC integers arrive in Lua as integers, GC reals as floats" )
  {
    GenericContainer a;
    a.set_map();
    a["i"].set_int( 5 );
    a["l"].set_long( ( long_type( 1 ) << 53 ) + 1 );
    a["lmax"].set_long( std::numeric_limits<long_type>::max() );
    a["r"].set_real( 5.0 );
    a["vi"].set_vec_int( 1 );
    a["vi"].get_vec_int()[0] = 9;
    a["vl"].set_vec_long( 1 );
    a["vl"].get_vec_long()[0] = std::numeric_limits<long_type>::min();
    lua.GC_to_global( a, "g" );
    run( lua,
         "assert(math.type(g.i) == 'integer' and g.i == 5)\n"
         "assert(math.type(g.l) == 'integer' and g.l == 9007199254740993)\n"
         "assert(g.lmax == math.maxinteger and math.type(g.lmax) == 'integer')\n"
         "assert(math.type(g.r) == 'float' and g.r == 5.0)\n"
         "assert(math.type(g.vi[1]) == 'integer' and g.vi[1] == 9)\n"
         "assert(math.type(g.vl[1]) == 'integer' and g.vl[1] == math.mininteger)\n" );
  }
  SECTION( "vectors of integers beyond 2^53 are exact" )
  {
    run( lua, "v = {9007199254740993, 1}" );
    GenericContainer r = fetch( lua, "v" );
    REQUIRE( r.get_type() == GC_type::VEC_LONG );
    REQUIRE( r.get_vec_long()[0] == 9007199254740993LL );
  }
  SECTION( "integer beyond 2^53 mixed with floats is not squeezed into doubles" )
  {
    run( lua, "v = {9007199254740993, 1.5}" );
    GenericContainer r = fetch( lua, "v" );
    REQUIRE( r.get_type() == GC_type::VECTOR );
    REQUIRE( r[0].get_long() == 9007199254740993LL );
    REQUIRE( r[1].get_real() == 1.5 );
  }
}

// ---------------------------------------------------------------------------
// Lua stack balance
// ---------------------------------------------------------------------------

TEST_CASE( "lua: stack height is unchanged by the entry points", "[lua][stack]" )
{
  LuaInterpreter lua;
  lua_State *    L = state_of( lua );
  REQUIRE( L != nullptr );
  lua_pushstring( L, "caller value 1" );
  lua_pushinteger( L, 99 );
  int const top0 = lua_gettop( L );

  run( lua,
       "sc = 42\nsr = 1.5\nss = 'hello'\nsb = true\n"
       "tab = {1, 2, 3}\nmp = {a = 1, b = {c = 2}}\n"
       "function f(a) return a.x + 1 end\n"
       "function ft(a) return {a.x, a.x * 2} end\n"
       "function boom(a) error('kaboom') end\n"
       "function nothing(a) end\n" );
  REQUIRE( lua_gettop( L ) == top0 );

  GenericContainer gc;

  SECTION( "global_to_GC on scalars, many times" )
  {
    for ( int k = 0; k < 1000; ++k )
    {
      lua.global_to_GC( "sc", gc );
      lua.global_to_GC( "sr", gc );
      lua.global_to_GC( "ss", gc );
      lua.global_to_GC( "sb", gc );
      REQUIRE( lua_gettop( L ) == top0 );
    }
    lua.global_to_GC( "sc", gc );
    REQUIRE( gc.get_int() == 42 );
  }
  SECTION( "global_to_GC on tables does not wipe the caller's stack" )
  {
    for ( int k = 0; k < 100; ++k )
    {
      lua.global_to_GC( "tab", gc );
      lua.global_to_GC( "mp", gc );
    }
    REQUIRE( lua_gettop( L ) == top0 );
    REQUIRE( lua_tointeger( L, -1 ) == 99 );
    REQUIRE( std::string( lua_tostring( L, 1 ) ) == "caller value 1" );
  }
  SECTION( "global_to_GC errors leave the stack alone" )
  {
    REQUIRE_THROWS( lua.global_to_GC( "does_not_exist", gc ) );
    REQUIRE_THROWS( lua.global_to_GC( "f", gc ) );  // a function
    REQUIRE( lua_gettop( L ) == top0 );
    run( lua, "cyc = {}; cyc.me = cyc; bad = {[true] = 1}" );
    REQUIRE_THROWS( lua.global_to_GC( "cyc", gc ) );
    REQUIRE_THROWS( lua.global_to_GC( "bad", gc ) );
    REQUIRE( lua_gettop( L ) == top0 );
  }
  SECTION( "GC_to_global, many times and with an exception on the way" )
  {
    GenericContainer a;
    a.set_map();
    a["v"].set_vec_real( 3 );
    a["s"].set_string( "x" );
    for ( int k = 0; k < 1000; ++k ) lua.GC_to_global( a, "g" );
    REQUIRE( lua_gettop( L ) == top0 );
  }
  SECTION( "execute and do_file, success and failure" )
  {
    for ( int k = 0; k < 200; ++k ) run( lua, "local x = 1" );
    REQUIRE( lua_gettop( L ) == top0 );
    REQUIRE_THROWS( lua.execute( "this is not lua" ) );
    REQUIRE_THROWS( lua.execute( "error('runtime')" ) );
    REQUIRE_THROWS( lua.do_file( "/nonexistent/dir/no_such_file.lua" ) );
    REQUIRE( lua_gettop( L ) == top0 );
  }
  SECTION( "call, success and errors" )
  {
    GenericContainer in;
    in.set_map();
    in["function"].set_string( "f" );
    in["args"].set_map();
    in["args"]["x"].set_int( 41 );
    for ( int k = 0; k < 1000; ++k )
    {
      lua.call( in, gc );
      REQUIRE( lua_gettop( L ) == top0 );
    }
    REQUIRE( gc.get_int() == 42 );

    in["function"].set_string( "ft" );
    lua.call( in, gc );
    REQUIRE( lua_gettop( L ) == top0 );
    REQUIRE( gc.get_type() == GC_type::VEC_INTEGER );
    REQUIRE( gc.get_vec_int()[1] == 82 );

    in["function"].set_string( "nothing" );
    lua.call( in, gc );
    REQUIRE( gc.get_type() == GC_type::NOTYPE );
    REQUIRE( lua_gettop( L ) == top0 );

    in["function"].set_string( "boom" );
    REQUIRE_THROWS( lua.call( in, gc ) );
    in["function"].set_string( "not_a_function" );
    REQUIRE_THROWS( lua.call( in, gc ) );
    REQUIRE( lua_gettop( L ) == top0 );
  }
  SECTION( "error message of a failing call is reported" )
  {
    GenericContainer in;
    in.set_map();
    in["function"].set_string( "boom" );
    in["args"].set_map();
    try
    {
      lua.call( in, gc );
      FAIL( "call must throw" );
    }
    catch ( std::exception const & e )
    {
      REQUIRE( std::string( e.what() ).find( "kaboom" ) != std::string::npos );
    }
  }
}

TEST_CASE( "lua: free functions on a raw lua_State balance the stack", "[lua][stack]" )
{
  RawState         rs;
  lua_State *      L = rs.L;
  GenericContainer gc;
  gc.set_map();
  gc["a"] = make_vec_bool( { true, false } );
  gc["b"].set_vec_string( 2 );
  gc["c"].set_real( 2.5 );
  int const top0 = lua_gettop( L );
  for ( int k = 0; k < 1000; ++k )
  {
    Lua_GC_to_global( L, gc, "G" );
    GenericContainer back;
    Lua_global_to_GC( L, "G", back );
    REQUIRE( lua_gettop( L ) == top0 );
  }
  lua_pushnumber( L, 1 );
  REQUIRE_THROWS( Lua_global_to_GC( L, "missing", gc ) );
  REQUIRE( lua_gettop( L ) == top0 + 1 );
}

TEST_CASE( "lua: deeply nested GC to Lua does not overflow the Lua stack", "[lua][stack]" )
{
  LuaInterpreter   lua;
  lua_State *      L = state_of( lua );
  GenericContainer gc;
  gc.set_vector( 1 );
  GenericContainer * cur = &gc;
  for ( int k = 0; k < 150; ++k )
  {
    cur->get_vector()[0].set_vector( 1 );
    cur = &cur->get_vector()[0];
  }
  cur->get_vector()[0].set_int( 7 );
  int const top0 = lua_gettop( L );
  lua.GC_to_global( gc, "deep" );
  REQUIRE( lua_gettop( L ) == top0 );
  GenericContainer back = fetch( lua, "deep" );
  // the innermost {7} comes back as a typed vector, the 150 outer levels as VECTORs
  GenericContainer const * p = &back;
  for ( int k = 0; k < 150; ++k )
  {
    REQUIRE( p->get_type() == GC_type::VECTOR );
    p = &p->get_vector()[0];
  }
  REQUIRE( p->get_type() == GC_type::VEC_INTEGER );
  REQUIRE( p->get_vec_int()[0] == 7 );
}

// ---------------------------------------------------------------------------
// Ownership of the interpreter
// ---------------------------------------------------------------------------

// BEGIN-MOVE-TESTS
static_assert( !std::is_copy_constructible_v<LuaInterpreter> );
static_assert( !std::is_copy_assignable_v<LuaInterpreter> );
static_assert( std::is_nothrow_move_constructible_v<LuaInterpreter> );
static_assert( std::is_nothrow_move_assignable_v<LuaInterpreter> );

TEST_CASE( "lua: LuaInterpreter is move-only", "[lua][move]" )
{
  SECTION( "move construction transfers the state" )
  {
    LuaInterpreter a;
    run( a, "keep = 123" );
    LuaInterpreter b( std::move( a ) );
    REQUIRE( state_of( a ) == nullptr );
    REQUIRE( fetch( b, "keep" ).get_int() == 123 );
    GenericContainer gc;
    REQUIRE_THROWS( a.execute( "x = 1" ) );
    REQUIRE_THROWS( a.global_to_GC( "keep", gc ) );
    REQUIRE_THROWS( a.GC_to_global( gc, "k" ) );
    GenericContainer in;
    in.set_map();
    in["function"].set_string( "f" );
    in["args"].set_map();
    REQUIRE_THROWS( a.call( in, gc ) );
    REQUIRE_THROWS( a.do_file( "x.lua" ) );
    // a is destroyed here with a null state: must not crash
  }
  SECTION( "move assignment closes the old state and takes the new one" )
  {
    LuaInterpreter a;
    LuaInterpreter b;
    run( a, "who = 'a'" );
    run( b, "who = 'b'" );
    b = std::move( a );
    REQUIRE( state_of( a ) == nullptr );
    REQUIRE( fetch( b, "who" ).get_string() == "a" );
  }
  SECTION( "self move assignment keeps the state" )
  {
    LuaInterpreter a;
    run( a, "v = 5" );
    LuaInterpreter & r = a;
    a                  = std::move( r );
    REQUIRE( fetch( a, "v" ).get_int() == 5 );
  }
  SECTION( "moved-to object can be moved again and assigned back into a moved-from one" )
  {
    LuaInterpreter a;
    run( a, "v = 8" );
    LuaInterpreter b( std::move( a ) );
    a = std::move( b );
    REQUIRE( fetch( a, "v" ).get_int() == 8 );
    REQUIRE( state_of( b ) == nullptr );
  }
}
// END-MOVE-TESTS

TEST_CASE( "lua: interactive() works on the state of the instance", "[lua][interactive]" )
{
  LuaInterpreter lua;
  run( lua, "seed = 41" );
  lua_State * L    = state_of( lua );
  int const   top0 = lua_gettop( L );

  // "-e stat" runs a statement and returns: no REPL and no stdin involved.
  char const *  argv[]     = { "lua", "-e", "seen = seed + 1", nullptr };
  char const *  messages[] = { nullptr };
  int const     status     = lua.interactive( 3, argv, messages, "> " );
  REQUIRE( status == 0 );
  REQUIRE( lua_gettop( L ) == top0 );
  REQUIRE( fetch( lua, "seen" ).get_int() == 42 );
  // and the interpreter is still usable afterwards
  run( lua, "assert(seed == 41)" );
}

#endif  // GENERIC_CONTAINER_TEST_HAS_LUA
