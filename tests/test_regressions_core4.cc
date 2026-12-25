/*--------------------------------------------------------------------------*\
 |  Regression tests, fourth batch of core bugs: mat_type whose vector      |
 |  storage disagrees with nr*nc (promotions, copyto_mat_*, get_row/        |
 |  get_column), moved-from matrices, nullptr/0 used as `where`, strong     |
 |  exception safety of promote_to_*, const get_pointer<T>() accessors, and |
 |  integer set()/constructor overloads.                                    |
 |  Run under ASan/UBSan.                                                   |
\*--------------------------------------------------------------------------*/

#include "gc_test_utils.hh"

#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <new>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

using namespace GC_namespace;

// ---------------------------------------------------------------------------
// allocation failure injection (armed only inside the tests of this file)
// ---------------------------------------------------------------------------
namespace
{
  std::atomic<long> g_alloc_countdown{ -1 };  // < 0: disarmed; otherwise fail when it reaches 0
}

void * operator new( std::size_t const n )
{
  long c{ g_alloc_countdown.load( std::memory_order_relaxed ) };
  if ( c >= 0 )
  {
    g_alloc_countdown.store( c - 1, std::memory_order_relaxed );
    if ( c == 0 ) throw std::bad_alloc();
  }
  if ( void * const p{ std::malloc( n ? n : 1 ) } ) return p;
  throw std::bad_alloc();
}

void operator delete( void * p ) noexcept { std::free( p ); }
void operator delete( void * p, std::size_t ) noexcept { std::free( p ); }

namespace
{
  // a matrix whose vector storage no longer matches nr*nc
  template <typename M> M make_inconsistent_grown()
  {
    M m( 2, 2 );
    m.push_back( typename M::value_type{} );  // size 5, nr*nc == 4
    return m;
  }

  template <typename M> M make_inconsistent_shrunk()
  {
    M m( 2, 2 );
    m.pop_back();  // size 3, nr*nc == 4
    return m;
  }
}  // namespace

// 1 ------------------------------------------------------------------------
TEST_CASE( "matrix promotions reject storage that differs from nr*nc", "[core4][mat]" )
{
  {
    GenericContainer gc;
    gc.set_mat_int( 2, 2 );
    gc.get_mat_int().push_back( 7 );
    CHECK_THROWS_AS( gc.promote_to_mat_long(), std::runtime_error );
    CHECK_THROWS_AS( gc.promote_to_mat_real(), std::runtime_error );
    CHECK_THROWS_AS( gc.promote_to_mat_complex(), std::runtime_error );
    CHECK( gc.get_type() == GC_type::MAT_INTEGER );  // strong guarantee: unchanged
    CHECK( gc.get_mat_int().size() == 5 );
  }
  {
    GenericContainer gc;
    gc.set_mat_long( 2, 2 );
    gc.get_mat_long().push_back( 7 );
    CHECK_THROWS_AS( gc.promote_to_mat_real(), std::runtime_error );
    CHECK_THROWS_AS( gc.promote_to_mat_complex(), std::runtime_error );
    CHECK( gc.get_type() == GC_type::MAT_LONG );
  }
  {
    GenericContainer gc;
    gc.set_mat_real( 2, 2 );
    gc.get_mat_real().push_back( 7 );
    CHECK_THROWS_AS( gc.promote_to_mat_complex(), std::runtime_error );
    CHECK( gc.get_type() == GC_type::MAT_REAL );
  }
  {  // consistent matrices still promote, element by element
    GenericContainer gc;
    gc.set_mat_int( 2, 2 );
    for ( int k{ 0 }; k < 4; ++k ) gc.get_mat_int()[static_cast<std::size_t>( k )] = k + 1;
    gc.promote_to_mat_real();
    REQUIRE( gc.get_type() == GC_type::MAT_REAL );
    CHECK( gc.get_mat_real().num_rows() == 2 );
    CHECK( gc.get_mat_real().num_cols() == 2 );
    CHECK( gc.get_mat_real()( 1, 1 ) == 4.0 );
    gc.promote_to_mat_complex();
    CHECK( gc.get_mat_complex()( 1, 0 ) == complex_type( 2.0, 0.0 ) );
  }
}

TEST_CASE( "copyto_mat_* reject storage smaller than nr*nc", "[core4][mat]" )
{
  GenericContainer gc;
  mat_real_type    out;

  gc.set_mat_int( 2, 2 );
  gc.get_mat_int().pop_back();
  mat_int_type oi;
  CHECK_THROWS_AS( gc.copyto_mat_int( oi ), std::runtime_error );
  mat_long_type ol;
  CHECK_THROWS_AS( gc.copyto_mat_long( ol ), std::runtime_error );
  CHECK_THROWS_AS( gc.copyto_mat_real( out ), std::runtime_error );
  mat_complex_type oc;
  CHECK_THROWS_AS( gc.copyto_mat_complex( oc ), std::runtime_error );

  gc.set_mat_long( 2, 2 );
  gc.get_mat_long().pop_back();
  CHECK_THROWS_AS( gc.copyto_mat_long( ol ), std::runtime_error );
  CHECK_THROWS_AS( gc.copyto_mat_real( out ), std::runtime_error );
  CHECK_THROWS_AS( gc.copyto_mat_complex( oc ), std::runtime_error );

  gc.set_mat_real( 2, 2 );
  gc.get_mat_real().pop_back();
  CHECK_THROWS_AS( gc.copyto_mat_real( out ), std::runtime_error );
  CHECK_THROWS_AS( gc.copyto_mat_complex( oc ), std::runtime_error );

  gc.set_mat_complex( 2, 2 );
  gc.get_mat_complex().pop_back();
  CHECK_THROWS_AS( gc.copyto_mat_complex( oc ), std::runtime_error );

  // consistent input still works
  gc.set_mat_real( 2, 2 );
  gc.get_mat_real()( 1, 0 ) = 5.0;
  gc.copyto_mat_real( out );
  CHECK( out( 1, 0 ) == 5.0 );
}

// 2 ------------------------------------------------------------------------
TEST_CASE( "mat_type get_row/get_column check the storage size", "[core4][mat]" )
{
  auto check = []<typename M>( M const & m )
  {
    std::vector<typename M::value_type> v( 2 );
    typename M::value_type              buf[2];
    CHECK_THROWS_AS( m.get_row( 0, v ), std::runtime_error );
    CHECK_THROWS_AS( m.get_row( std::size_t{ 1 }, v ), std::runtime_error );
    CHECK_THROWS_AS( m.get_column( 1, v ), std::runtime_error );
    CHECK_THROWS_AS( m.get_row( std::size_t{ 0 }, static_cast<typename M::value_type *>( buf ) ), std::runtime_error );
    CHECK_THROWS_AS( m.get_column( std::size_t{ 1 }, static_cast<typename M::value_type *>( buf ) ), std::runtime_error );
  };
  check( make_inconsistent_shrunk<mat_int_type>() );
  check( make_inconsistent_shrunk<mat_real_type>() );
  check( make_inconsistent_shrunk<mat_complex_type>() );

  mat_real_type m( 2, 2 );
  m( 0, 1 ) = 3.0;
  m( 1, 1 ) = 4.0;
  std::vector<real_type> c, r;
  m.get_column( 1, c );
  m.get_row( 1, r );
  CHECK( c == std::vector<real_type>{ 3.0, 4.0 } );
  CHECK( r == std::vector<real_type>{ 0.0, 4.0 } );
  real_type buf[2];
  m.get_column( std::size_t{ 1 }, buf );
  CHECK( buf[1] == 4.0 );
  m.get_row( std::size_t{ 1 }, buf );
  CHECK( buf[1] == 4.0 );
}

TEST_CASE( "a moved-from mat_type is an empty 0 x 0 matrix", "[core4][mat]" )
{
  mat_real_type a( 2, 3 );
  a( 1, 2 ) = 9.0;
  mat_real_type b( std::move( a ) );
  CHECK( a.num_rows() == 0 );
  CHECK( a.num_cols() == 0 );
  CHECK( a.empty() );
  CHECK( b.num_rows() == 2 );
  CHECK( b.num_cols() == 3 );
  CHECK( b( 1, 2 ) == 9.0 );

  mat_real_type c;
  c = std::move( b );
  CHECK( b.num_rows() == 0 );
  CHECK( b.num_cols() == 0 );
  CHECK( b.empty() );
  CHECK( c( 1, 2 ) == 9.0 );

  mat_real_type & cr{ c };
  c = std::move( cr );  // self move-assignment keeps the value
  CHECK( c.num_rows() == 2 );
  CHECK( c( 1, 2 ) == 9.0 );

  mat_real_type d( c );  // copy semantics unchanged
  CHECK( d == c );
  CHECK( c.num_rows() == 2 );
  d = c;
  CHECK( d == c );
  static_assert( std::is_nothrow_move_constructible_v<mat_real_type> );
  static_assert( std::is_nothrow_move_assignable_v<mat_real_type> );

  // a moved-from matrix no longer reports a size its storage does not have
  CHECK_THROWS_AS( a( 0, 0 ), std::runtime_error );
  std::vector<real_type> v;
  CHECK_THROWS_AS( a.get_row( 0, v ), std::runtime_error );
}

// 3 ------------------------------------------------------------------------
TEST_CASE( "0 and nullptr as `where` never build string_view(nullptr)", "[core4][nullptr]" )
{
  GenericContainer gc;
  gc["key"] = 5;
  gc["flag"] = true;
  GenericContainer const & c = gc;
  CHECK( gc( "key", 0 ).get_int() == 5 );
  CHECK( gc( "key", nullptr ).get_int() == 5 );
  CHECK( c( "key", 0 ).get_int() == 5 );
  CHECK( c( "key", nullptr ).get_int() == 5 );
  CHECK_THROWS_AS( gc( "nokey", 0 ), std::runtime_error );
  CHECK_THROWS_AS( c( "nokey", nullptr ), std::runtime_error );
  vec_string_type const path{ "key" };
  CHECK( gc( path, nullptr ).get_int() == 5 );
  CHECK( c( path, nullptr ).get_int() == 5 );

  CHECK( c.get_map_int( "key", nullptr ) == 5 );
  CHECK( c.get_map_int( "key", 0 ) == 5 );
  CHECK( c.get_map_number( "key", 0 ) == 5.0 );
  CHECK( c.get_map_bool( "flag", nullptr ) );
  CHECK_THROWS_AS( c.get_map_int( "nokey", nullptr ), std::runtime_error );

  GenericContainer v;
  v.set_vec_real( 3 );
  v.get_vec_real()[1] = 2.5;
  GenericContainer const & cv = v;
  CHECK( cv.get_number_at( 1, 0 ) == 2.5 );
  CHECK( cv.get_number_at( 1, nullptr ) == 2.5 );
  CHECK( cv.get_complex_number_at( 1, 0 ) == complex_type( 2.5, 0.0 ) );
  CHECK( cv.get_complex_number_at( 1, nullptr ) == complex_type( 2.5, 0.0 ) );
  real_type re{ 0 }, im{ 1 };
  cv.get_complex_number_at( 1, re, im, nullptr );
  CHECK( re == 2.5 );
  CHECK( im == 0.0 );
  CHECK_THROWS_AS( cv.get_number_at( 3, 0 ), std::runtime_error );

  GenericContainer b;
  b.set_vec_bool( 3 );
  b.get_vec_bool()[1] = true;
  GenericContainer const & cb = b;
  CHECK( cb.get_bool_at( 1, 0 ) );    // no 2-D sibling: selects (i, where)
  CHECK( cb.get_bool_at( 1, nullptr ) );
  CHECK( !cb.get_bool_at( 0, 0 ) );
  CHECK_THROWS_AS( cb.get_bool_at( 9, 0 ), std::runtime_error );

  GenericContainer s;
  s.set_vec_string( 2 );
  s.get_vec_string()[1] = "x";
  GenericContainer const & cs = s;
  CHECK( cs.get_string_at( 1, 0 ) == "x" );
  CHECK( cs.get_string_at( 1, nullptr ) == "x" );
  GenericContainer vg;
  vg.set_vector( 2 );
  vg( 1 ) = "g";
  GenericContainer const & cg = vg;
  CHECK( cg.get_gc_at( 1, nullptr ).get_string() == "g" );
  CHECK( cg.get_gc_at( 1, 0 ).get_string() == "g" );

  // (i, 0) / (i, j) on matrices must still pick the 2-D accessors
  GenericContainer m;
  m.set_mat_real( 2, 2 );
  m.get_mat_real()( 1, 0 ) = 7.0;
  GenericContainer const & cm = m;
  CHECK( m.get_real_at( 1, 0 ) == 7.0 );
  CHECK( cm.get_real_at( 1, 0 ) == 7.0 );
  CHECK( cm.get_real_at( 0, 0 ) == 0.0 );
  CHECK( cm.get_real_at( 1, 0, "w" ) == 7.0 );
  CHECK_THROWS_AS( cm.get_real_at( 5, nullptr ), std::runtime_error );  // 1-D form on a matrix: type error
  GenericContainer vi;
  vi.set_vec_int( 3 );
  vi.get_vec_int()[2] = 4;
  GenericContainer const & cvi = vi;
  CHECK( cvi.get_int_at( 2, nullptr ) == 4 );
  GenericContainer vl;
  vl.set_vec_long( 3 );
  vl.get_vec_long()[2] = 6;
  GenericContainer const & cvl = vl;
  CHECK( cvl.get_long_at( 2, nullptr ) == 6 );
  GenericContainer vc;
  vc.set_vec_complex( 2 );
  vc.get_vec_complex()[1] = complex_type( 1.0, 2.0 );
  GenericContainer const & cvc = vc;
  CHECK( cvc.get_complex_at( 1, nullptr ) == complex_type( 1.0, 2.0 ) );
  GenericContainer mi;
  mi.set_mat_int( 2, 2 );
  mi.get_mat_int()( 1, 0 ) = 3;
  GenericContainer const & cmi = mi;
  CHECK( cmi.get_int_at( 1, 0 ) == 3 );

  // merge(gc, nullptr)
  GenericContainer a2, b2;
  a2["x"] = 1;
  b2["y"] = 2;
  a2.merge( b2, nullptr );
  CHECK( a2["y"].get_int() == 2 );
}

// 4/5 (behavioural) ---------------------------------------------------------
TEST_CASE( "from_gc/merge with overlapping sources still replace/merge correctly", "[core4][overlap]" )
{
  GenericContainer gc;
  gc["a"]["x"] = 1;
  gc["a"]["y"] = std::string( "text" );
  gc["b"] = 2;
  gc["a"].from_gc( gc );  // destination lives inside the source
  CHECK( gc["a"]["b"].get_int() == 2 );
  CHECK( gc["a"]["a"]["x"].get_int() == 1 );

  GenericContainer m;
  m["p"]["q"] = 1;
  m["r"] = 2;
  m.merge( m["p"], "ctx" );  // source inside the destination
  CHECK( m["q"].get_int() == 1 );
  CHECK( m["p"]["q"].get_int() == 1 );
  CHECK( m["r"].get_int() == 2 );

  GenericContainer t;
  t["k"]["a"] = 1;
  t["k"]["b"]["c"] = 3;
  t["k"].merge( t, "ctx" );
  CHECK( t["k"]["k"]["b"]["c"].get_int() == 3 );

  GenericContainer s;
  s["k"] = 1;
  uint8_t  buf[256];
  int32_t const n{ s.serialize( 256, buf ) };
  GenericContainer d;
  d["old"] = 1;
  CHECK( d.de_serialize( n, buf ) == n );
  CHECK( d["k"].get_int() == 1 );
  CHECK( !d.exists( "old" ) );
}

// 6 ------------------------------------------------------------------------
namespace
{
  // Run `f` with the k-th allocation failing, k = 0, 1, 2, ...  After every
  // failed attempt the container must be exactly as before; stops after
  // the first attempt that succeeds.  Returns the number of failures seen.
  template <typename F> int fail_each_allocation( GenericContainer & gc, GenericContainer const & before, F && f )
  {
    int failures{ 0 };
    for ( long k{ 0 }; k < 64; ++k )
    {
      bool threw{ false };
      g_alloc_countdown.store( k );
      try
      {
        f( gc );
      }
      catch ( std::bad_alloc const & )
      {
        threw = true;
      }
      g_alloc_countdown.store( -1 );
      if ( !threw ) break;
      ++failures;
      REQUIRE( gc == before );
      REQUIRE( gc.get_type() == before.get_type() );
    }
    g_alloc_countdown.store( -1 );
    return failures;
  }
}  // namespace

TEST_CASE( "promote_to_* keeps the old value when the allocation fails", "[core4][promote][exception]" )
{
  {
    GenericContainer gc;
    gc.set_vec_int( 50 );
    for ( int k{ 0 }; k < 50; ++k ) gc.get_vec_int()[static_cast<std::size_t>( k )] = k;
    GenericContainer const before{ gc };
    int const              nfail{ fail_each_allocation( gc, before, []( GenericContainer & g ) { g.promote_to_vec_real(); } ) };
    CHECK( nfail >= 1 );
    CHECK( gc.get_type() == GC_type::VEC_REAL );
    CHECK( gc.get_vec_real()[49] == 49.0 );
  }
  {
    GenericContainer gc;
    gc.set_vec_bool( 20 );
    gc.get_vec_bool()[3] = true;
    GenericContainer const before{ gc };
    CHECK( fail_each_allocation( gc, before, []( GenericContainer & g ) { g.promote_to_mat_int(); } ) >= 1 );
    CHECK( gc.get_type() == GC_type::MAT_INTEGER );
    CHECK( gc.get_mat_int()( 3, 0 ) == 1 );
  }
  {
    GenericContainer gc;
    gc.set_mat_int( 4, 3 );
    gc.get_mat_int()( 2, 1 ) = 8;
    GenericContainer const before{ gc };
    CHECK( fail_each_allocation( gc, before, []( GenericContainer & g ) { g.promote_to_mat_real(); } ) >= 1 );
    CHECK( gc.get_type() == GC_type::MAT_REAL );
    CHECK( gc.get_mat_real()( 2, 1 ) == 8.0 );
  }
  {
    GenericContainer gc;
    gc.set_vec_string( 3 );
    gc.get_vec_string()[0] = std::string( 200, 'a' );  // copying it allocates too
    gc.get_vec_string()[2] = "z";
    GenericContainer const before{ gc };
    CHECK( fail_each_allocation( gc, before, []( GenericContainer & g ) { g.promote_to_vector(); } ) >= 1 );
    CHECK( gc.get_type() == GC_type::VECTOR );
    CHECK( gc( 2 ).get_string() == "z" );
    CHECK( gc( 0 ).get_string().size() == 200 );
  }
  {
    GenericContainer gc;
    gc.set_vec_real( 10 );
    gc.get_vec_real()[9] = 1.5;
    GenericContainer const before{ gc };
    CHECK( fail_each_allocation( gc, before, []( GenericContainer & g ) { g.promote_to_vec_complex(); } ) >= 1 );
    CHECK( gc.get_vec_complex()[9] == complex_type( 1.5, 0.0 ) );
  }
}

// 7 ------------------------------------------------------------------------
TEST_CASE( "template integer set() and constructor are exercised", "[core4][integers]" )
{
  {
    GenericContainer gc;
    gc.set( short{ 3 } );
    CHECK( gc.get_type() == GC_type::INTEGER );
    CHECK( gc.get_int() == 3 );
    gc.set( 1LL );
    CHECK( gc.get_as_long() == 1 );
    gc.set( static_cast<unsigned char>( 5 ) );
    CHECK( gc.get_type() == GC_type::INTEGER );
    CHECK( gc.get_int() == 5 );
    gc.set( static_cast<unsigned short>( 65535 ) );
    CHECK( gc.get_int() == 65535 );
    gc.set( static_cast<signed char>( -4 ) );
    CHECK( gc.get_int() == -4 );
  }
  {
    GenericContainer const a( short{ 2 } );
    CHECK( a.get_type() == GC_type::INTEGER );
    CHECK( a.get_int() == 2 );
    GenericContainer const b( static_cast<unsigned char>( 200 ) );
    CHECK( b.get_int() == 200 );
    GenericContainer const c( 7LL );
    CHECK( c.get_as_long() == 7 );
  }
  {
    // size_t: whatever its width, set(), the constructor and operator= must agree
    std::size_t const n{ 3 };
    GenericContainer  viaAssign;
    viaAssign = n;
    GenericContainer viaSet;
    viaSet.set( n );
    GenericContainer const viaCtor( n );
    CHECK( viaSet.get_type() == viaAssign.get_type() );
    CHECK( viaCtor.get_type() == viaAssign.get_type() );
    CHECK( viaSet.get_as_long() == 3 );
    CHECK( viaCtor.get_as_long() == 3 );
    // documented mapping: types that fit in 32 bits are INTEGER, wider ones LONG
    GC_type const expected{ sizeof( std::size_t ) <= sizeof( int_type ) ? GC_type::INTEGER : GC_type::LONG };
    if ( viaAssign.get_type() != expected ) WARN( "size_t is not stored per sizeof rule (value-dependent mapping?)" );
  }
}

// 8 ------------------------------------------------------------------------
TEST_CASE( "const get_pointer<T>() and get_pointer_at<T>() for object types", "[core4][pointer]" )
{
  int x{ 5 };
  int y{ 6 };
  {
    GenericContainer gc;
    gc.set_pointer( &x );
    GenericContainer const & c = gc;
    static_assert( std::is_same_v<decltype( c.get_pointer<int>() ), int const &> );
    static_assert( std::is_same_v<decltype( gc.get_pointer<int>() ), int &> );
    CHECK( c.get_pointer<int>() == 5 );
    CHECK( &c.get_pointer<int>() == &x );
    CHECK( c.get_pointer<int *>() == &x );  // pointer T keeps its behaviour
    gc.get_pointer<int>() = 9;
    CHECK( x == 9 );
    GenericContainer notptr;
    notptr.set_int( 1 );
    GenericContainer const & cn = notptr;
    CHECK_THROWS_AS( cn.get_pointer<int>(), std::runtime_error );
  }
  {
    GenericContainer gc;
    gc.set_vec_pointer( 2 );
    gc.get_vec_pointer()[0] = &x;
    gc.get_vec_pointer()[1] = &y;
    GenericContainer const & c = gc;
    static_assert( std::is_same_v<decltype( c.get_pointer_at<int>( 0 ) ), int const &> );
    static_assert( std::is_same_v<decltype( gc.get_pointer_at<int>( 0 ) ), int &> );
    CHECK( c.get_pointer_at<int>( 1 ) == 6 );
    CHECK( &c.get_pointer_at<int>( 0 ) == &x );
    CHECK( c.get_pointer_at<int *>( 1 ) == &y );
    CHECK_THROWS_AS( c.get_pointer_at<int>( 2 ), std::runtime_error );
  }
}
