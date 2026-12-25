/*--------------------------------------------------------------------------*\
 |  Regression tests, third batch of core bugs: const 2-D accessors and     |
 |  literal 0, nullptr C strings, load/from_gc/to_gc replacing (not merging)|
 |  maps, 2-D accessors that modified the container before throwing,        |
 |  inconsistent promotion lists, push_bool on an empty container,          |
 |  get_map_int(initializer_list), dump() indent, integer overload          |
 |  ambiguities (size_t, long, long long, ...), get_pointer on non-const    |
 |  containers, get_ppvoid constness, subnormals as integers, NaN imaginary |
 |  part printing, mat_type shrink, mat_complex printing, serialize(span)   |
 |  size, move-assignment into a descendant.                                |
 |  Run under ASan/UBSan.                                                   |
\*--------------------------------------------------------------------------*/

#include "gc_test_utils.hh"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <sstream>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

using namespace GC_namespace;
using Catch::Matchers::ContainsSubstring;

namespace
{
  constexpr std::size_t kMaxIdx = std::numeric_limits<std::size_t>::max();

  // type that a C++ integer of the given width is stored as
  template <typename T> constexpr GC_type stored_as()
  {
    return sizeof( T ) <= sizeof( int_type ) ? GC_type::INTEGER : GC_type::LONG;
  }
}  // namespace

// 1 ------------------------------------------------------------------------
TEST_CASE( "const 2-D accessors accept two integer indices", "[regression3][const]" )
{
  GenericContainer gc;
  gc.get_real_at( 1, 1 ) = 7.0;  // creates a 2x2 matrix
  gc.get_real_at( 0, 1 ) = 3.0;
  GenericContainer const & c = gc;
  CHECK( c.get_real_at( 1, 1 ) == 7.0 );
  CHECK( c.get_real_at( 0, 1 ) == 3.0 );
  CHECK( c.get_real_at( 0, 0 ) == 0.0 );  // 0 literal: used to become string_view(nullptr)
  CHECK( c.get_real_at( 1, 1, "where" ) == 7.0 );
  CHECK_THROWS_AS( c.get_real_at( 2, 0 ), std::runtime_error );

  GenericContainer mi;
  mi.get_int_at( 1, 0 ) = 4;
  GenericContainer const & ci = mi;
  CHECK( ci.get_int_at( 1, 0 ) == 4 );

  GenericContainer ml;
  ml.get_long_at( 0, 1 ) = 5;
  CHECK( std::as_const( ml ).get_long_at( 0, 1 ) == 5 );

  GenericContainer mc;
  mc.get_complex_at( 1, 0 ) = complex_type( 1, 2 );
  CHECK( std::as_const( mc ).get_complex_at( 1, 0 ) == complex_type( 1, 2 ) );

  // operator()( size_t, 0 ) on a const vector
  GenericContainer v;
  v.set_vector( 2 );
  v[1].set_int( 9 );
  GenericContainer const & cv = v;
  CHECK( cv( 1, 0 ).get_int() == 9 );
  CHECK( cv( 1, nullptr ).get_int() == 9 );
  CHECK( v( 1, 0 ).get_int() == 9 );
  CHECK( cv( 1, "ctx" ).get_int() == 9 );
}

// 2 ------------------------------------------------------------------------
TEST_CASE( "nullptr C string is the empty string", "[regression3][string]" )
{
  char const * p = nullptr;
  GenericContainer a;
  a = p;
  REQUIRE( a.get_type() == GC_type::STRING );
  CHECK( a.get_string().empty() );

  GenericContainer b;
  b.set( p );
  REQUIRE( b.get_type() == GC_type::STRING );
  CHECK( b.get_string().empty() );

  GenericContainer const c( p );
  REQUIRE( c.get_type() == GC_type::STRING );
  CHECK( c.get_string().empty() );
}

// 3 ------------------------------------------------------------------------
TEST_CASE( "load/from_gc/to_gc replace the destination, they do not merge", "[regression3][load]" )
{
  GenericContainer src;
  src["a"] = 1;
  src["m"]["x"] = 10;

  GenericContainer dst;
  dst["old"] = 5;
  dst["m"]["y"] = 20;
  dst.load( src );
  CHECK( dst == src );
  CHECK( dst.get_num_elements() == 2 );
  CHECK_FALSE( dst.exists( "old" ) );
  CHECK_FALSE( dst( "m" ).exists( "y" ) );

  // nested maps inside a vector
  GenericContainer vs;
  vs.set_vector( 1 );
  vs[0]["k"] = 1;
  GenericContainer vd;
  vd.set_vector( 3 );
  vd[0]["stale"] = 1;
  vd[2] = 3;
  vd.from_gc( vs );
  CHECK( vd == vs );
  CHECK( vd.get_num_elements() == 1 );
  CHECK_FALSE( vd( 0 ).exists( "stale" ) );

  // to_gc
  GenericContainer out;
  out["junk"] = 1;
  out["m"]["y"] = 2;
  src.to_gc( out );
  CHECK( out == src );

  GenericContainer big = gc_test::make_maximal_gc();
  GenericContainer copy;
  copy["junk"]["deep"] = 1;
  copy.load( big );
  CHECK( gc_test::gc_equal( copy, big ) );
}

TEST_CASE( "merge keeps merging nested maps", "[regression3][load]" )
{
  GenericContainer a;
  a["m"]["x"] = 1;
  a["m"]["y"] = 2;
  a["keep"] = 3;
  GenericContainer b;
  b["m"]["y"] = 20;
  b["m"]["z"] = 30;
  b["v"].set_vector( 1 );
  b["v"][0]["q"] = 1;
  a.merge( b, "" );
  CHECK( std::as_const( a )( "m" )( "x" ).get_int() == 1 );
  CHECK( std::as_const( a )( "m" )( "y" ).get_int() == 20 );
  CHECK( std::as_const( a )( "m" )( "z" ).get_int() == 30 );
  CHECK( std::as_const( a )( "keep" ).get_int() == 3 );
  CHECK( std::as_const( a )( "v" )( 0 )( "q" ).get_int() == 1 );
  // merging into a vector-valued key replaces (deep copy), it does not merge
  GenericContainer c;
  c["v"].set_vector( 2 );
  c["v"][0]["stale"] = 1;
  c.merge( b, "" );
  CHECK( std::as_const( c )( "v" ) == std::as_const( b )( "v" ) );
}

// 4 ------------------------------------------------------------------------
TEST_CASE( "a throwing 2-D get_*_at leaves the container unchanged", "[regression3][bounds]" )
{
  GenericContainer v;
  v.set_vec_int( vec_int_type{ 1, 2, 3 } );
  CHECK_THROWS_AS( v.get_real_at( 5, 0 ), std::runtime_error );
  CHECK_THROWS_AS( v.get_real_at( 0, 1 ), std::runtime_error );
  CHECK( v.get_type() == GC_type::VEC_INTEGER );
  CHECK_THROWS_AS( v.get_long_at( 3, 0 ), std::runtime_error );
  CHECK( v.get_type() == GC_type::VEC_INTEGER );
  CHECK_THROWS_AS( v.get_complex_at( 0, 7 ), std::runtime_error );
  CHECK( v.get_type() == GC_type::VEC_INTEGER );
  CHECK( v.get_num_elements() == 3 );

  GenericContainer vb;
  vb.set_vec_bool( vec_bool_type{ true, false } );
  CHECK_THROWS_AS( vb.get_int_at( 2, 0 ), std::runtime_error );
  CHECK( vb.get_type() == GC_type::VEC_BOOL );

  // in range: the promotion happens
  CHECK( v.get_real_at( 2, 0 ) == 3.0 );
  CHECK( v.get_type() == GC_type::MAT_REAL );

  // wrong type: nothing changes
  GenericContainer s;
  s.set_string( "x" );
  CHECK_THROWS_AS( s.get_real_at( 0, 0 ), std::runtime_error );
  CHECK( s.get_type() == GC_type::STRING );

  // i+1 / j+1 overflow on an empty container
  GenericContainer e;
  CHECK_THROWS_AS( e.get_int_at( kMaxIdx, 0 ), std::runtime_error );
  CHECK_THROWS_AS( e.get_long_at( 0, kMaxIdx ), std::runtime_error );
  CHECK_THROWS_AS( e.get_real_at( kMaxIdx, kMaxIdx ), std::runtime_error );
  CHECK_THROWS_AS( e.get_complex_at( kMaxIdx / 2, kMaxIdx / 2 ), std::runtime_error );
  CHECK( e.get_type() == GC_type::NOTYPE );

  // existing matrix: out of range throws and nothing changes
  GenericContainer m;
  m.set_mat_real( 2, 2 );
  CHECK_THROWS_AS( m.get_real_at( 2, 0 ), std::runtime_error );
  CHECK( m.get_type() == GC_type::MAT_REAL );
  CHECK_THROWS_AS( m.get_complex_at( 2, 0 ), std::runtime_error );
  CHECK( m.get_type() == GC_type::MAT_REAL );
}

// 5 ------------------------------------------------------------------------
TEST_CASE( "promotion lists are consistent", "[regression3][promote]" )
{
  {
    GenericContainer gc;
    gc.set_complex( 1, 2 );
    gc.promote_to_mat_complex();
    REQUIRE( gc.get_type() == GC_type::MAT_COMPLEX );
    CHECK( std::as_const( gc ).get_mat_complex()( 0, 0 ) == complex_type( 1, 2 ) );
  }
  {
    GenericContainer gc;
    gc.set_vec_complex( vec_complex_type{ complex_type( 1, 1 ), complex_type( 2, -2 ) } );
    gc.promote_to_mat_complex();
    REQUIRE( gc.get_type() == GC_type::MAT_COMPLEX );
    CHECK( std::as_const( gc ).get_mat_complex().num_rows() == 2 );
    CHECK( std::as_const( gc ).get_mat_complex().num_cols() == 1 );
    CHECK( std::as_const( gc ).get_mat_complex()( 1, 0 ) == complex_type( 2, -2 ) );
  }
  {
    GenericContainer gc;
    gc.set_long( 5 );
    gc.promote_to_mat_long();
    REQUIRE( gc.get_type() == GC_type::MAT_LONG );
    CHECK( std::as_const( gc ).get_mat_long()( 0, 0 ) == 5 );
    gc.set_long( 6 );
    gc.promote_to_mat_real();
    REQUIRE( gc.get_type() == GC_type::MAT_REAL );
    CHECK( std::as_const( gc ).get_mat_real()( 0, 0 ) == 6.0 );
  }
  {
    // promote_to_complex is idempotent on VEC_COMPLEX and rejects VEC_POINTER
    GenericContainer gc;
    gc.set_vec_complex( vec_complex_type{ complex_type( 1, 1 ) } );
    CHECK_NOTHROW( gc.promote_to_complex() );
    CHECK( gc.get_type() == GC_type::VEC_COMPLEX );
    gc.set_vec_int( vec_int_type{ 1, 2 } );
    gc.promote_to_complex();
    CHECK( gc.get_type() == GC_type::VEC_COMPLEX );

    GenericContainer p;
    p.set_vec_pointer( 2 );
    CHECK_THROWS_WITH( p.promote_to_complex(), ContainsSubstring( "promote_to_complex" ) );
    CHECK( p.get_type() == GC_type::VEC_POINTER );
    CHECK_THROWS_WITH( p.promote_to_vec_complex(), ContainsSubstring( "promote_to_vec_complex" ) );
  }
  {
    // the get_* accessors accept exactly what promote_* handles
    GenericContainer gc;
    gc.set_vec_complex( vec_complex_type{ complex_type( 1, 1 ), complex_type( 3, 4 ) } );
    CHECK( gc.get_complex_at( 1, 0 ) == complex_type( 3, 4 ) );
    CHECK( gc.get_type() == GC_type::MAT_COMPLEX );

    GenericContainer l;
    l.set_vec_long( vec_long_type{ 4, 5 } );
    CHECK( l.get_long_at( 1, 0 ) == 5 );
    CHECK( l.get_type() == GC_type::MAT_LONG );

    GenericContainer r;
    r.set_long( 7 );
    CHECK( r.get_real_at( 0, 0 ) == 7.0 );
    CHECK( r.get_type() == GC_type::MAT_REAL );

    GenericContainer ml;
    ml.set_mat_long( 1, 2 );
    ml.get_long_at( 0, 1 ) = 8;
    CHECK( ml.get_mat_complex()( 0, 1 ) == complex_type( 8, 0 ) );
    CHECK( ml.get_type() == GC_type::MAT_COMPLEX );

    GenericContainer c;
    c.set_complex( 2, 3 );
    CHECK( c.get_mat_complex()( 0, 0 ) == complex_type( 2, 3 ) );

    GenericContainer vc;
    vc.set_vec_complex( vec_complex_type{ complex_type( 1, 0 ) } );
    CHECK( vc.get_mat_complex().num_rows() == 1 );
    CHECK( vc.get_type() == GC_type::MAT_COMPLEX );
  }
}

// 6 ------------------------------------------------------------------------
TEST_CASE( "push_bool on an empty container creates a vec_bool", "[regression3][push]" )
{
  GenericContainer gc;
  gc.push_bool( true );
  gc.push_bool( false );
  REQUIRE( gc.get_type() == GC_type::VEC_BOOL );
  CHECK( gc.get_vec_bool() == vec_bool_type{ true, false } );
}

// 7 ------------------------------------------------------------------------
TEST_CASE( "get_map_int(initializer_list) accepts what get_as_int accepts", "[regression3][map]" )
{
  GenericContainer gc;
  gc["s"] = "text";
  gc["l"] = static_cast<long_type>( 12 );
  gc["r"] = 7.0;
  gc["b"] = true;
  gc["i"] = 3;
  CHECK( gc.get_map_int( { "missing", "l" } ) == 12 );
  CHECK( gc.get_map_int( { "s", "r" } ) == 7 );  // a string key is skipped
  CHECK( gc.get_map_int( { "b" } ) == 1 );
  CHECK( gc.get_map_int( { "i" } ) == 3 );
  CHECK( gc.get_map_int( "l" ) == 12 );
  CHECK( gc.get_map_int( vec_string_type{ "x", "r" } ) == 7 );
  CHECK_THROWS_AS( gc.get_map_int( { "s", "none" } ), std::runtime_error );
}

// 8 ------------------------------------------------------------------------
TEST_CASE( "dump passes the indent to nested calls", "[regression3][dump]" )
{
  GenericContainer gc;
  gc["a"]["b"]["c"].set_vec_real( vec_real_type{ 1, 2, 3 } );
  gc["a"]["v"].set_vector( 2 );
  gc["a"]["v"][0]["k"]["z"] = 1;
  gc["a"]["v"][1] = 2;
  std::ostringstream os;
  gc.dump( os, "", "--" );
  std::string const out{ os.str() };
  CHECK_THAT( out, ContainsSubstring( "------" ) );  // depth 3 -> six dashes
  CHECK( out.find( "    " ) == std::string::npos );  // the default indent never shows up
}

// 9 ------------------------------------------------------------------------
TEST_CASE( "any integer type can be stored, assigned and constructed", "[regression3][integers]" )
{
  std::vector<int> v{ 1, 2, 3 };
  {
    GenericContainer gc;
    // size_t is 32 or 64 bits depending on the platform: check against the
    // documented mapping instead of assuming LONG.
    gc = v.size();
    CHECK( gc.get_type() == stored_as<std::size_t>() );
    CHECK( gc.get_as_ulong() == 3 );
    gc.set( v.size() );
    CHECK( gc.get_type() == stored_as<std::size_t>() );
    CHECK( gc.get_as_ulong() == 3 );
    GenericContainer const g( v.size() );
    CHECK( g.get_type() == stored_as<std::size_t>() );
    CHECK( g.get_as_ulong() == 3 );
  }
  {
    GenericContainer a;
    a = 1L;
    CHECK( a.get_type() == stored_as<long>() );
    a = 2LL;
    CHECK( a.get_type() == stored_as<long long>() );
    CHECK( a.get_as_long() == 2 );
    a = 3UL;
    CHECK( a.get_type() == stored_as<unsigned long>() );
    a = 4ULL;
    CHECK( a.get_type() == stored_as<unsigned long long>() );
    CHECK( a.get_as_long() == 4 );
    a = std::ptrdiff_t{ -5 };
    CHECK( a.get_as_long() == -5 );
    a = std::size_t{ 6 };
    CHECK( a.get_as_long() == 6 );
    a = short{ -7 };
    CHECK( a.get_type() == GC_type::INTEGER );
    CHECK( a.get_int() == -7 );
    a = static_cast<unsigned short>( 65535 );
    CHECK( a.get_type() == GC_type::INTEGER );
    CHECK( a.get_int() == 65535 );
    a = static_cast<signed char>( -3 );
    CHECK( a.get_type() == GC_type::INTEGER );
    CHECK( a.get_int() == -3 );
    a = 'A';
    CHECK( a.get_type() == GC_type::INTEGER );
    CHECK( a.get_int() == 65 );
    a = true;
    CHECK( a.get_type() == GC_type::BOOL );
  }
  {
    // exact overloads keep their behaviour
    GenericContainer a;
    a = int32_t{ 5 };
    CHECK( a.get_type() == GC_type::INTEGER );
    a = int64_t{ 5 };
    CHECK( a.get_type() == GC_type::LONG );
    a = uint32_t{ 5 };
    CHECK( a.get_type() == GC_type::INTEGER );
    a = uint32_t{ 4000000000u };
    CHECK( a.get_type() == GC_type::LONG );
    a = uint64_t{ 5 };
    CHECK( a.get_type() == GC_type::LONG );
  }
  {
    // values above the long_type range throw and leave the container unchanged
    GenericContainer a;
    a = 11;
    CHECK_THROWS_AS( a = std::numeric_limits<unsigned long long>::max(), std::runtime_error );
    CHECK_THROWS_AS( a = std::numeric_limits<std::size_t>::max(), std::runtime_error );
    CHECK_THROWS_AS( a.set( std::numeric_limits<std::size_t>::max() ), std::runtime_error );
    CHECK_THROWS_AS( GenericContainer( std::numeric_limits<std::size_t>::max() ), std::runtime_error );
    CHECK( a.get_type() == GC_type::INTEGER );
    a = static_cast<unsigned long long>( std::numeric_limits<int64_t>::max() );
    CHECK( a.get_long() == std::numeric_limits<int64_t>::max() );
    a = std::numeric_limits<long long>::min();
    CHECK( a.get_long() == std::numeric_limits<int64_t>::min() );
  }
  {
    // get_value with the same types
    GenericContainer a;
    a = 5;
    std::size_t        s{ 0 };
    long               l{ 0 };
    long long          ll{ 0 };
    unsigned long long ull{ 0 };
    short              sh{ 0 };
    unsigned           u{ 0 };
    a.get_value( s );
    a.get_value( l );
    a.get_value( ll );
    a.get_value( ull );
    a.get_value( sh );
    a.get_value( u );
    CHECK( s == 5 );
    CHECK( l == 5 );
    CHECK( ll == 5 );
    CHECK( ull == 5 );
    CHECK( sh == 5 );
    CHECK( u == 5 );
    a = -1;
    CHECK_THROWS_AS( a.get_value( s ), std::runtime_error );
    a = 100000;
    CHECK_THROWS_AS( a.get_value( sh ), std::runtime_error );
    a = std::string( "x" );
    CHECK_THROWS_AS( a.get_value( l ), std::runtime_error );
  }
}

// 10 -----------------------------------------------------------------------
TEST_CASE( "get_pointer<T*>() on a non-const container returns the stored pointer", "[regression3][pointer]" )
{
  int              x = 5;
  GenericContainer gc;
  gc.set_pointer( &x );
  int * p = gc.get_pointer<int *>();
  CHECK( p == &x );
  void * vp = gc.get_pointer<void *>();
  CHECK( vp == &x );
  CHECK( std::as_const( gc ).get_pointer<int *>() == &x );
  CHECK( &gc.get_pointer<int>() == &x );  // object type: reference to the pointee
  gc.get_pointer<int>() = 6;
  CHECK( x == 6 );
  static_assert( std::is_same_v<decltype( gc.get_pointer<int *>() ), int *> );

  GenericContainer s;
  s = 1;
  CHECK_THROWS_AS( s.get_pointer<void *>(), std::runtime_error );
}

TEST_CASE( "get_pointer_at is bounds checked and never promotes", "[regression3][pointer]" )
{
  int              a = 1;
  int              b = 2;
  GenericContainer gc;
  gc.set_vec_pointer( vec_pointer_type{ &a, &b } );
  CHECK( gc.get_pointer_at<int *>( 1 ) == &b );
  CHECK( std::as_const( gc ).get_pointer_at<int *>( 0 ) == &a );
  CHECK( &gc.get_pointer_at<int>( 1 ) == &b );
  gc.get_pointer_at<int>( 0 ) = 10;
  CHECK( a == 10 );
  CHECK_THROWS_AS( gc.get_pointer_at<int *>( 2 ), std::runtime_error );
  CHECK_THROWS_AS( std::as_const( gc ).get_pointer_at<int *>( kMaxIdx ), std::runtime_error );
  CHECK_THROWS_AS( gc.get_pointer_at<int>( 5 ), std::runtime_error );
  CHECK( gc.get_type() == GC_type::VEC_POINTER );
  CHECK( gc.get_num_elements() == 2 );

  // a VECTOR whose elements are pointers still works
  GenericContainer v;
  v.set_vector( 1 );
  v[0].set_pointer( &b );
  CHECK( v.get_pointer_at<int *>( 0 ) == &b );
  CHECK_THROWS_AS( v.get_pointer_at<int *>( 1 ), std::runtime_error );

  GenericContainer n;
  n = 1;
  CHECK_THROWS_AS( n.get_pointer_at<int *>( 0 ), std::runtime_error );
  CHECK( n.get_type() == GC_type::INTEGER );
}

// 11 -----------------------------------------------------------------------
TEST_CASE( "get_ppvoid constness", "[regression3][pointer]" )
{
  int              x = 1;
  GenericContainer gc;
  gc.set_pointer( &x );
  static_assert( std::is_same_v<decltype( gc.get_ppvoid() ), void **> );
  static_assert( std::is_same_v<decltype( std::as_const( gc ).get_ppvoid() ), void * const *> );
  CHECK( *std::as_const( gc ).get_ppvoid() == &x );
  int y = 2;
  *gc.get_ppvoid() = &y;
  CHECK( gc.get_pvoid() == &y );
}

// 12 -----------------------------------------------------------------------
TEST_CASE( "subnormals are not integral values", "[regression3][numeric]" )
{
  double const sub = std::numeric_limits<double>::denorm_min();
  CHECK_FALSE( GC_details::is_integral_value( sub ) );
  CHECK_FALSE( GC_details::is_integral_value( 5.0 + 1e-14 ) );
  CHECK( GC_details::is_integral_value( 0.0 ) );
  CHECK( GC_details::is_integral_value( -3.0 ) );
  CHECK( GC_details::is_integral_value( 1e300 ) );
  CHECK_FALSE( GC_details::is_integral_value( std::numeric_limits<double>::quiet_NaN() ) );
  CHECK_FALSE( GC_details::is_integral_value( std::numeric_limits<double>::infinity() ) );
  GenericContainer gc;
  gc = sub;
  CHECK_THROWS_AS( gc.get_as_int(), std::runtime_error );
}

// 13 -----------------------------------------------------------------------
TEST_CASE( "to_string(complex) prints a NaN imaginary part", "[regression3][print]" )
{
  double const nan = std::numeric_limits<double>::quiet_NaN();
  CHECK_THAT( to_string( complex_type( 1, nan ) ), ContainsSubstring( "nan" ) );
  CHECK_THAT( to_string( complex_type( 1, nan ) ), ContainsSubstring( "i" ) );
  CHECK( to_string( complex_type( 1, 2 ) ) == "1+2i" );
  CHECK( to_string( complex_type( 1, -2 ) ) == "1-2i" );
  CHECK( to_string( complex_type( 1, 0 ) ) == "1" );
}

// 14 -----------------------------------------------------------------------
TEST_CASE( "assignment returns a mutable reference, push_complex takes const&", "[regression3][api]" )
{
  GenericContainer a;
  GenericContainer b;
  b = 1;
  static_assert( std::is_same_v<decltype( a = b ), GenericContainer &> );
  ( a = b ) = 5;  // chained mutation
  CHECK( a.get_int() == 5 );
  complex_type const c( 1, 2 );
  GenericContainer   v;
  v.push_complex( c );
  v.push_complex( complex_type( 3, 4 ) );
  CHECK( v.get_vec_complex() == vec_complex_type{ complex_type( 1, 2 ), complex_type( 3, 4 ) } );
}

// 15 -----------------------------------------------------------------------
TEST_CASE( "mat_type access checks the real storage size", "[regression3][mat]" )
{
  mat_real_type m( 3, 3 );
  m( 2, 2 ) = 1.0;
  CHECK( m( 2, 2 ) == 1.0 );
  static_cast<std::vector<real_type> &>( m ).resize( 4 );  // shrink behind the matrix's back
  CHECK( m( 0, 1 ) == 0.0 );
  CHECK_THROWS_AS( m( 2, 2 ), std::runtime_error );
  CHECK_THROWS_AS( std::as_const( m )( 1, 2 ), std::runtime_error );
}

// 16 -----------------------------------------------------------------------
TEST_CASE( "mat_complex printing is uniform across columns", "[regression3][print]" )
{
  mat_complex_type m( 1, 3 );
  m( 0, 0 ) = complex_type( 1, 2 );
  m( 0, 1 ) = complex_type( 3, -4 );
  m( 0, 2 ) = complex_type( 5, 0 );
  std::ostringstream os;
  os << m;
  CHECK( os.str() == "        1+2i         3-4i            5\n" );

  mat_int_type       mi( 1, 2 );
  vec_bool_type      vb{ true, false };
  vec_complex_type   vc{ complex_type( 1, 1 ) };
  std::ostringstream o2;
  o2 << mi << vb << vc;
  CHECK_FALSE( o2.str().empty() );
}

// 17 -----------------------------------------------------------------------
TEST_CASE( "operator()(key) still reports the keys on failure", "[regression3][keys]" )
{
  GenericContainer gc;
  gc["alpha"] = 1;
  gc["beta"] = 2;
  CHECK( gc( "alpha" ).get_int() == 1 );
  CHECK( std::as_const( gc )( "beta" ).get_int() == 2 );
  CHECK_THROWS_WITH( gc( "gamma" ), ContainsSubstring( "alpha" ) && ContainsSubstring( "beta" ) );
  CHECK_THROWS_WITH( std::as_const( gc )( "gamma" ), ContainsSubstring( "alpha" ) && ContainsSubstring( "beta" ) );
}

// 18 -----------------------------------------------------------------------
TEST_CASE( "serialize(span)/de_serialize(span) reject sizes above INT32_MAX", "[regression3][serialize]" )
{
  if constexpr ( sizeof( std::size_t ) > 4 )
  {
    static std::uint8_t byte{ 0 };
    std::size_t const   huge{ static_cast<std::size_t>( std::numeric_limits<std::int32_t>::max() ) + 1 };
    GenericContainer    gc;
    gc = 1;
    // the pointer is never dereferenced: the size check throws first
    CHECK_THROWS_AS( gc.serialize( std::span<std::uint8_t>( &byte, huge ) ), std::runtime_error );
    CHECK_THROWS_AS( gc.de_serialize( std::span<std::uint8_t const>( &byte, huge ) ), std::runtime_error );
  }
  // normal round trip through spans still works
  GenericContainer gc;
  gc["a"] = 1;
  std::vector<std::uint8_t> buf( static_cast<std::size_t>( gc.mem_size() ) );
  CHECK( gc.serialize( std::span<std::uint8_t>( buf ) ) > 0 );
  GenericContainer back;
  CHECK( back.de_serialize( std::span<std::uint8_t const>( buf ) ) > 0 );
  CHECK( back == gc );
}

// 19 -----------------------------------------------------------------------
TEST_CASE( "move-assigning a container into its own descendant is safe", "[regression3][move]" )
{
  {
    GenericContainer gc;
    gc["x"] = 1;
    gc["a"] = 2;
    gc["a"] = std::move( gc );
    REQUIRE( gc.get_type() == GC_type::MAP );
    REQUIRE( gc.exists( "a" ) );
    REQUIRE( std::as_const( gc )( "a" ).get_type() == GC_type::MAP );
    CHECK( std::as_const( gc )( "a" )( "x" ).get_int() == 1 );
    CHECK( std::as_const( gc )( "a" )( "a" ).get_int() == 2 );
  }
  {
    GenericContainer gc;
    gc["m"]["x"] = 1;
    gc["m"]["y"] = std::move( gc );
    REQUIRE( gc.get_type() == GC_type::MAP );
    CHECK( std::as_const( gc )( "m" )( "y" )( "m" )( "x" ).get_int() == 1 );
  }
  {
    GenericContainer v;
    v.set_vector( 2 );
    v[0] = 5;
    v[1] = std::move( v );
    REQUIRE( v.get_type() == GC_type::VECTOR );
    REQUIRE( v.get_num_elements() == 2 );
    CHECK( std::as_const( v )( 1 ).get_type() == GC_type::VECTOR );
    CHECK( std::as_const( v )( 1 )( 0 ).get_int() == 5 );
  }
  {
    // ordinary moves are unchanged
    GenericContainer a;
    a["k"] = 1;
    GenericContainer b;
    b = std::move( a );
    CHECK( std::as_const( b )( "k" ).get_int() == 1 );
    CHECK( a.get_type() == GC_type::NOTYPE );
    GenericContainer c;
    c["z"]["q"] = 4;
    c = std::move( c["z"] );  // source inside the destination
    CHECK( std::as_const( c )( "q" ).get_int() == 4 );
  }
}
