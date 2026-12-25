/*--------------------------------------------------------------------------*\
 |  Coverage tests: public functions that no other test executes.           |
 |                                                                          |
 |  scalar constructors / set(), matrix helpers, typed pointers, get_map_*, |
 |  get_if_exists, serialize, table writers, JSON/YAML/TOML free functions, |
 |  to_yaml of every vector/matrix type, the C API output functions, the    |
 |  error paths of all of them, and every promote_to_* / copyto_* from      |
 |  every source type.                                                      |
\*--------------------------------------------------------------------------*/

#include "gc_test_utils.hh"

#include "GenericContainer/GenericContainerInterface_C.h"
#include "GenericContainer/GenericContainerInterface_json.hh"
#include "GenericContainer/GenericContainerInterface_toml.hh"
#include "GenericContainer/GenericContainerInterface_yaml.hh"

#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <limits>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unistd.h>
#include <utility>
#include <vector>

using namespace GC_namespace;
using gc_test::gc_equal;

namespace
{
  using Cx = complex_type;

  // ---------------------------------------------------------------------------
  // helpers
  // ---------------------------------------------------------------------------

  int g_dummy_a{ 1 };
  int g_dummy_b{ 2 };

  //! element value `k` of type T (complex: k - i k)
  template <typename T> T mk( int const k )
  {
    if constexpr ( std::is_same_v<T, Cx> )
      return Cx( static_cast<real_type>( k ), -static_cast<real_type>( k ) );
    else
      return static_cast<T>( k );
  }

  //! convert the complex number `z` to T (the real part for real/integer types)
  template <typename T> T conv( Cx const & z )
  {
    if constexpr ( std::is_same_v<T, Cx> )
      return z;
    else if constexpr ( std::is_same_v<T, bool> )
      return z.real() != 0;
    else if constexpr ( std::is_floating_point_v<T> )
      return static_cast<T>( z.real() );
    else
      return static_cast<T>( std::lround( z.real() ) );
  }

  //! numeric content of a container: `nr x nc`, column major
  struct Desc
  {
    std::size_t     nr{ 1 };
    std::size_t     nc{ 1 };
    std::vector<Cx> v;
  };

  template <typename T> std::vector<T> as_vec( Desc const & d )
  {
    std::vector<T> out;
    for ( auto const & z : d.v ) out.push_back( conv<T>( z ) );
    return out;
  }

  template <typename T> mat_type<T> as_mat( Desc const & d )
  {
    mat_type<T> m( d.nr, d.nc );
    for ( std::size_t k{ 0 }; k < d.v.size(); ++k ) m[k] = conv<T>( d.v[k] );
    return m;
  }

  constexpr int num_gc_types{ 21 };

  GC_type type_at( int const i ) { return static_cast<GC_type>( i ); }

  //! `natural`: non negative integral values (convertible to every numeric type),
  //! otherwise fractional / negative / complex values.
  Desc desc_of( GC_type const t, bool const natural )
  {
    switch ( t )
    {
      case GC_type::NOTYPE: return { 1, 1, { Cx( 0, 0 ) } };
      case GC_type::BOOL: return { 1, 1, { Cx( 1, 0 ) } };
      case GC_type::INTEGER: return { 1, 1, { Cx( 7, 0 ) } };
      case GC_type::LONG: return { 1, 1, { Cx( 8, 0 ) } };
      case GC_type::REAL: return { 1, 1, { natural ? Cx( 3, 0 ) : Cx( 2.5, 0 ) } };
      case GC_type::COMPLEX: return { 1, 1, { natural ? Cx( 3, 0 ) : Cx( 2.5, 1.5 ) } };
      case GC_type::VEC_BOOL: return { 3, 1, { Cx( 1, 0 ), Cx( 0, 0 ), Cx( 1, 0 ) } };
      case GC_type::VEC_INTEGER:
        return { 3, 1, { Cx( 1, 0 ), Cx( natural ? 2 : -2, 0 ), Cx( 3, 0 ) } };
      case GC_type::VEC_LONG:
        return { 3, 1, { Cx( 4, 0 ), Cx( natural ? 5 : -5, 0 ), Cx( 6, 0 ) } };
      case GC_type::VEC_REAL:
        return { 3, 1, natural ? std::vector<Cx>{ Cx( 7, 0 ), Cx( 8, 0 ), Cx( 9, 0 ) }
                               : std::vector<Cx>{ Cx( 1.5, 0 ), Cx( -2.5, 0 ), Cx( 3.5, 0 ) } };
      case GC_type::VEC_COMPLEX:
        return { 2, 1, natural ? std::vector<Cx>{ Cx( 10, 0 ), Cx( 11, 0 ) } : std::vector<Cx>{ Cx( 1, 2 ), Cx( 3, -4 ) } };
      case GC_type::MAT_INTEGER:
        return { 2, 2, { Cx( 1, 0 ), Cx( 2, 0 ), Cx( natural ? 3 : -3, 0 ), Cx( 4, 0 ) } };
      case GC_type::MAT_LONG:
        return { 2, 2, { Cx( 5, 0 ), Cx( 6, 0 ), Cx( natural ? 7 : -7, 0 ), Cx( 8, 0 ) } };
      case GC_type::MAT_REAL:
        return { 2, 2, natural ? std::vector<Cx>{ Cx( 9, 0 ), Cx( 10, 0 ), Cx( 11, 0 ), Cx( 12, 0 ) }
                               : std::vector<Cx>{ Cx( 0.5, 0 ), Cx( -1.5, 0 ), Cx( 2.5, 0 ), Cx( -3.5, 0 ) } };
      case GC_type::MAT_COMPLEX:
        return { 2, 2, natural ? std::vector<Cx>{ Cx( 13, 0 ), Cx( 14, 0 ), Cx( 15, 0 ), Cx( 16, 0 ) }
                               : std::vector<Cx>{ Cx( 1, 1 ), Cx( 2, -2 ), Cx( 3, 3 ), Cx( 4, -4 ) } };
      case GC_type::VECTOR: return { 1, 3, { Cx( 1, 0 ), Cx( 2, 0 ), Cx( 3, 0 ) } };  // [int 1, long 2, real 3.0]
      case GC_type::POINTER:
      case GC_type::STRING:
      case GC_type::VEC_POINTER:
      case GC_type::VEC_STRING:
      case GC_type::MAP: break;
    }
    return {};
  }

  //! a container of type `t` holding `d` (non numeric types ignore `d`)
  GenericContainer build( GC_type const t, Desc const & d )
  {
    GenericContainer g;
    switch ( t )
    {
      case GC_type::NOTYPE: break;
      case GC_type::POINTER: g.set_pointer( &g_dummy_a ); break;
      case GC_type::BOOL: g.set_bool( conv<bool>( d.v[0] ) ); break;
      case GC_type::INTEGER: g.set_int( conv<int_type>( d.v[0] ) ); break;
      case GC_type::LONG: g.set_long( conv<long_type>( d.v[0] ) ); break;
      case GC_type::REAL: g.set_real( conv<real_type>( d.v[0] ) ); break;
      case GC_type::COMPLEX: g.set_complex( d.v[0] ); break;
      case GC_type::STRING: g.set_string( "str" ); break;
      case GC_type::VEC_POINTER: g.set_vec_pointer( vec_pointer_type{ &g_dummy_a, &g_dummy_b } ); break;
      case GC_type::VEC_BOOL: g.set_vec_bool( as_vec<bool>( d ) ); break;
      case GC_type::VEC_INTEGER: g.set_vec_int( as_vec<int_type>( d ) ); break;
      case GC_type::VEC_LONG: g.set_vec_long( as_vec<long_type>( d ) ); break;
      case GC_type::VEC_REAL: g.set_vec_real( as_vec<real_type>( d ) ); break;
      case GC_type::VEC_COMPLEX: g.set_vec_complex( as_vec<Cx>( d ) ); break;
      case GC_type::VEC_STRING: g.set_vec_string( vec_string_type{ "a", "b" } ); break;
      case GC_type::MAT_INTEGER: g.set_mat_int( as_mat<int_type>( d ) ); break;
      case GC_type::MAT_LONG: g.set_mat_long( as_mat<long_type>( d ) ); break;
      case GC_type::MAT_REAL: g.set_mat_real( as_mat<real_type>( d ) ); break;
      case GC_type::MAT_COMPLEX: g.set_mat_complex( as_mat<Cx>( d ) ); break;
      case GC_type::VECTOR:
        g.set_vector( 3 );
        g[0].set_int( 1 );
        g[1].set_long( 2 );
        g[2].set_real( 3.0 );
        break;
      case GC_type::MAP: g["k"].set_int( 1 ); break;
    }
    return g;
  }

  GenericContainer sample( GC_type const t, bool const natural = false ) { return build( t, desc_of( t, natural ) ); }

  using PromoteFn = GenericContainer const & ( GenericContainer::*)();

  //! `allowed` sources must convert to `expect( source type )`; every other source must
  //! throw std::runtime_error and leave the container untouched.
  void run_promote(
    char const *                                             name,
    PromoteFn const                                          fn,
    std::set<GC_type> const &                                allowed,
    std::function<GenericContainer( GC_type, Desc const & )> const & expect )
  {
    for ( int i{ 0 }; i < num_gc_types; ++i )
    {
      GC_type const t{ type_at( i ) };
      CAPTURE( name, std::string( to_string( t ) ) );
      GenericContainer       g{ sample( t ) };
      GenericContainer const before{ g };
      if ( allowed.count( t ) != 0 )
      {
        GenericContainer const & r{ ( g.*fn )() };
        CHECK( &r == &g );
        GenericContainer const want{ expect( t, desc_of( t, false ) ) };
        CHECK( g.get_type() == want.get_type() );
        CHECK( gc_equal( g, want ) );
      }
      else
      {
        CHECK_THROWS_AS( ( g.*fn )(), std::runtime_error );
        CHECK( gc_equal( g, before ) );
      }
    }
  }

  template <typename Out> struct Sentinel;
  template <typename T> struct Sentinel<std::vector<T>>
  {
    static std::vector<T> make() { return std::vector<T>{ mk<T>( 99 ) }; }
  };
  template <typename T> struct Sentinel<mat_type<T>>
  {
    static mat_type<T> make()
    {
      mat_type<T> m( 1, 2 );
      m( 0, 0 ) = mk<T>( 98 );
      m( 0, 1 ) = mk<T>( 99 );
      return m;
    }
  };

  //! Every source type: either the conversion succeeds with `expect( type )`, or it throws
  //! std::runtime_error and the output is untouched.
  template <typename Out, typename Fn, typename Expect>
  void run_copyto( char const * name, Fn const & fn, std::set<GC_type> const & allowed, Expect const & expect )
  {
    for ( int i{ 0 }; i < num_gc_types; ++i )
    {
      GC_type const t{ type_at( i ) };
      CAPTURE( name, std::string( to_string( t ) ) );
      GenericContainer const g{ sample( t, true ) };
      Out                    out{ Sentinel<Out>::make() };
      if ( allowed.count( t ) != 0 )
      {
        CHECK_NOTHROW( fn( g, out, "ctx" ) );
        CHECK( out == expect( t, desc_of( t, true ) ) );
      }
      else
      {
        CHECK_THROWS_AS( fn( g, out, "ctx" ), std::runtime_error );
        CHECK( out == Sentinel<Out>::make() );
      }
    }
  }

  std::set<GC_type> all_types_but( std::set<GC_type> const & excluded )
  {
    std::set<GC_type> res;
    for ( int i{ 0 }; i < num_gc_types; ++i )
      if ( excluded.count( type_at( i ) ) == 0 ) res.insert( type_at( i ) );
    return res;
  }

  std::string message_of( std::function<void()> const & f )
  {
    try
    {
      f();
    }
    catch ( std::exception const & e )
    {
      return e.what();
    }
    return {};
  }

  std::filesystem::path temp_file( std::string const & stem )
  {
    return std::filesystem::temp_directory_path() / ( stem + "_" + std::to_string( ::getpid() ) );
  }

  // C API guard: a fresh container that is deleted at the end of the scope
  struct CContainer
  {
    std::string id;
    explicit CContainer( char const * name ) : id( name ) { REQUIRE( GC_new( id.c_str() ) == 0 ); }
    ~CContainer() { GC_delete( id.c_str() ); }
    CContainer( CContainer const & )             = delete;
    CContainer & operator=( CContainer const & ) = delete;
    GenericContainer & root() const { return *static_cast<GenericContainer *>( GC_mem_ptr( id.c_str() ) ); }
  };

  void no_active_container()
  {
    REQUIRE( GC_new( "cov_tmp_active" ) == 0 );
    REQUIRE( GC_delete( "cov_tmp_active" ) == 0 );
  }

}  // namespace

// =============================================================================
// scalar constructors and set()
// =============================================================================

TEST_CASE( "constructors of every scalar type", "[coverage][ctor]" )
{
  { GenericContainer const g( true ); CHECK( g.get_type() == GC_type::BOOL ); CHECK( g.get_bool() ); }
  { GenericContainer const g( int_type{ -7 } ); CHECK( g.get_type() == GC_type::INTEGER ); CHECK( g.get_int() == -7 ); }
  { GenericContainer const g( long_type{ -5'000'000'000LL } ); CHECK( g.get_type() == GC_type::LONG ); CHECK( g.get_long() == -5'000'000'000LL ); }
  { GenericContainer const g( 1.5f ); CHECK( g.get_type() == GC_type::REAL ); CHECK( g.get_real() == 1.5 ); }
  { GenericContainer const g( -2.25 ); CHECK( g.get_type() == GC_type::REAL ); CHECK( g.get_real() == -2.25 ); }
  {
    GenericContainer const g( std::complex<float>( 1.5f, -2.5f ) );
    CHECK( g.get_type() == GC_type::COMPLEX );
    CHECK( g.get_complex() == Cx( 1.5, -2.5 ) );
  }
  {
    GenericContainer const g( Cx( 0.25, 4.0 ) );
    CHECK( g.get_type() == GC_type::COMPLEX );
    CHECK( g.get_complex() == Cx( 0.25, 4.0 ) );
  }
  { GenericContainer const g( "lit" ); CHECK( g.get_type() == GC_type::STRING ); CHECK( g.get_string() == "lit" ); }
  { GenericContainer const g( std::string( "str" ) ); CHECK( g.get_string() == "str" ); }
  { GenericContainer const g( std::string_view( "view" ) ); CHECK( g.get_type() == GC_type::STRING ); CHECK( g.get_string() == "view" ); }
  {
    GenericContainer const g( static_cast<void *>( &g_dummy_a ) );
    CHECK( g.get_type() == GC_type::POINTER );
    CHECK( g.get_pvoid() == &g_dummy_a );
  }

  SECTION( "unsigned values use the narrowest signed type that holds them" )
  {
    GenericContainer const small( uint_type{ 7 } );
    CHECK( small.get_type() == GC_type::INTEGER );
    CHECK( small.get_int() == 7 );
    GenericContainer const big( uint_type{ 4'000'000'000U } );
    CHECK( big.get_type() == GC_type::LONG );
    CHECK( big.get_long() == 4'000'000'000LL );
    GenericContainer const ul( ulong_type{ 9 } );
    CHECK( ul.get_type() == GC_type::LONG );
    CHECK( ul.get_long() == 9 );
    GenericContainer const edge( ulong_type{ static_cast<ulong_type>( std::numeric_limits<long_type>::max() ) } );
    CHECK( edge.get_long() == std::numeric_limits<long_type>::max() );
    CHECK_THROWS_AS( GenericContainer( std::numeric_limits<ulong_type>::max() ), std::runtime_error );
  }

  SECTION( "extra integral types" )
  {
    GenericContainer const s( short{ -3 } );
    CHECK( s.get_type() == GC_type::INTEGER );
    CHECK( s.get_int() == -3 );
    GenericContainer const uc( static_cast<unsigned char>( 200 ) );
    CHECK( uc.get_type() == GC_type::INTEGER );
    CHECK( uc.get_int() == 200 );
    GenericContainer const sz( std::size_t{ 10 } );
    CHECK( sz.get_as_long() == 10 );
    CHECK_THROWS_AS( GenericContainer( std::numeric_limits<std::size_t>::max() ), std::runtime_error );
  }
}

TEST_CASE( "set() and assignment of every scalar type", "[coverage][ctor]" )
{
  GenericContainer g;

  g.set( true );
  CHECK( g.get_type() == GC_type::BOOL );
  CHECK( g.get_bool() );

  g.set( int_type{ -4 } );
  CHECK( g.get_type() == GC_type::INTEGER );
  CHECK( g.get_int() == -4 );

  g.set( long_type{ 6'000'000'000LL } );
  CHECK( g.get_type() == GC_type::LONG );
  CHECK( g.get_long() == 6'000'000'000LL );

  g.set( uint_type{ 5 } );
  CHECK( g.get_type() == GC_type::INTEGER );
  CHECK( g.get_int() == 5 );
  g.set( uint_type{ 3'000'000'000U } );
  CHECK( g.get_type() == GC_type::LONG );
  CHECK( g.get_long() == 3'000'000'000LL );

  g.set( ulong_type{ 11 } );
  CHECK( g.get_type() == GC_type::LONG );
  CHECK( g.get_long() == 11 );
  CHECK_THROWS_AS( g.set( std::numeric_limits<ulong_type>::max() ), std::runtime_error );
  CHECK( g.get_long() == 11 );  // untouched by the failed set

  g.set( short{ 12 } );
  CHECK( g.get_type() == GC_type::INTEGER );
  CHECK( g.get_int() == 12 );

  g.set( 0.5f );
  CHECK( g.get_type() == GC_type::REAL );
  CHECK( g.get_real() == 0.5 );

  g.set( 3.75 );
  CHECK( g.get_type() == GC_type::REAL );
  CHECK( g.get_real() == 3.75 );

  g.set( std::complex<float>( 1.0f, 2.0f ) );
  CHECK( g.get_type() == GC_type::COMPLEX );
  CHECK( g.get_complex() == Cx( 1.0, 2.0 ) );

  g.set( Cx( -1.0, 0.5 ) );
  CHECK( g.get_complex() == Cx( -1.0, 0.5 ) );

  g.set( "chars" );
  CHECK( g.get_type() == GC_type::STRING );
  CHECK( g.get_string() == "chars" );

  char const * const null_chars{ nullptr };
  g.set( null_chars );
  CHECK( g.get_type() == GC_type::STRING );
  CHECK( g.get_string().empty() );

  g.set( std::string_view( "sv" ) );
  CHECK( g.get_string() == "sv" );

  g.set( static_cast<void *>( &g_dummy_b ) );
  CHECK( g.get_type() == GC_type::POINTER );
  CHECK( g.get_pvoid() == &g_dummy_b );

  g = std::complex<float>( 7.0f, -8.0f );
  CHECK( g.get_type() == GC_type::COMPLEX );
  CHECK( g.get_complex() == Cx( 7.0, -8.0 ) );
}

// =============================================================================
// Box move assignment: both operands hold the same alternative
// =============================================================================

TEST_CASE( "move assignment between containers of the same stored type", "[coverage][move]" )
{
  using Setter = std::function<void( GenericContainer &, std::size_t )>;
  std::vector<Setter> setters;
  setters.emplace_back( []( GenericContainer & g, std::size_t n ) { g.set_complex( Cx( static_cast<real_type>( n ), -1.0 ) ); } );
  setters.emplace_back( []( GenericContainer & g, std::size_t n ) { g.set_string( std::string( n, 'x' ) ); } );
  setters.emplace_back( []( GenericContainer & g, std::size_t n ) { g.set_vec_pointer( n ); } );
  setters.emplace_back( []( GenericContainer & g, std::size_t n ) { g.set_vec_bool( n ); } );
  setters.emplace_back( []( GenericContainer & g, std::size_t n ) { g.set_vec_int( n ); } );
  setters.emplace_back( []( GenericContainer & g, std::size_t n ) { g.set_vec_long( n ); } );
  setters.emplace_back( []( GenericContainer & g, std::size_t n ) { g.set_vec_real( n ); } );
  setters.emplace_back( []( GenericContainer & g, std::size_t n ) { g.set_vec_complex( n ); } );
  setters.emplace_back( []( GenericContainer & g, std::size_t n ) { g.set_vec_string( n ); } );
  setters.emplace_back( []( GenericContainer & g, std::size_t n ) { g.set_mat_int( n, 2 ); } );
  setters.emplace_back( []( GenericContainer & g, std::size_t n ) { g.set_mat_long( n, 2 ); } );
  setters.emplace_back( []( GenericContainer & g, std::size_t n ) { g.set_mat_real( n, 2 ); } );
  setters.emplace_back( []( GenericContainer & g, std::size_t n ) { g.set_mat_complex( n, 2 ); } );
  setters.emplace_back( []( GenericContainer & g, std::size_t n ) { g.set_vector( n ); } );

  for ( std::size_t k{ 0 }; k < setters.size(); ++k )
  {
    CAPTURE( k );
    GenericContainer a;
    GenericContainer b;
    GenericContainer ref;
    setters[k]( a, 2 );
    setters[k]( b, 5 );
    setters[k]( ref, 5 );
    REQUIRE( a.get_type() == b.get_type() );
    a = std::move( b );
    CHECK( a.get_type() == ref.get_type() );
    CHECK( gc_equal( a, ref ) );
    CHECK( b.empty() );  // NOLINT(bugprone-use-after-move): a moved-from container is NOTYPE by contract
  }

  SECTION( "vector of pointers promoted to a generic vector" )
  {
    GenericContainer a;
    a.set_vec_pointer( vec_pointer_type{ &g_dummy_a } );
    a.promote_to_vector();
    REQUIRE( a.get_type() == GC_type::VECTOR );
    CHECK( std::as_const( a )( 0 ).get_pvoid() == &g_dummy_a );
  }
}

// =============================================================================
// mat_type
// =============================================================================

TEMPLATE_TEST_CASE( "mat_type clear / empty / resize / rows / columns / info", "[coverage][mat]", int_type, long_type, real_type, complex_type )
{
  using M = mat_type<TestType>;
  M m;
  CHECK( m.empty() );
  CHECK( m.num_rows() == 0 );
  CHECK( m.num_cols() == 0 );

  SECTION( "resize with mixed integer types zero fills and keeps the shape" )
  {
    m.resize( 3, 2 );  // int, int
    CHECK_FALSE( m.empty() );
    CHECK( m.num_rows() == 3 );
    CHECK( m.num_cols() == 2 );
    CHECK( m.size() == 6 );
    for ( auto const & e : m ) CHECK( e == TestType{} );

    for ( std::size_t i{ 0 }; i < 3; ++i )
      for ( std::size_t j{ 0 }; j < 2; ++j ) m( i, j ) = mk<TestType>( static_cast<int>( 10 * i + j ) );

    m.resize( std::size_t{ 4 }, 2 );  // unsigned long, int
    CHECK( m.num_rows() == 4 );
    CHECK( m.num_cols() == 2 );
    for ( auto const & e : m ) CHECK( e == TestType{} );  // resize does not preserve the content

    m.resize( 2u, std::size_t{ 5 } );  // unsigned, unsigned long
    CHECK( m.num_rows() == 2 );
    CHECK( m.num_cols() == 5 );
    m.resize( static_cast<long long>( 1 ), static_cast<short>( 1 ) );
    CHECK( m.size() == 1 );
  }

  SECTION( "resize overflow throws and leaves the matrix untouched" )
  {
    m.resize( 2, 3 );
    m( 1, 2 ) = mk<TestType>( 5 );
    constexpr std::size_t big{ std::numeric_limits<std::size_t>::max() };
    CHECK_THROWS_AS( m.resize( big, 2 ), std::runtime_error );
    CHECK_THROWS_AS( m.resize( 2, big ), std::runtime_error );
    CHECK_THROWS_AS( M( big, 2 ), std::runtime_error );
    CHECK( m.num_rows() == 2 );
    CHECK( m.num_cols() == 3 );
    CHECK( m( 1, 2 ) == mk<TestType>( 5 ) );
  }

  SECTION( "clear" )
  {
    m.resize( 3, 3 );
    REQUIRE_FALSE( m.empty() );
    m.clear();
    CHECK( m.empty() );
    CHECK( m.num_rows() == 0 );
    CHECK( m.num_cols() == 0 );
    CHECK( m.size() == 0 );
    CHECK_THROWS_AS( m( 0, 0 ), std::runtime_error );
  }

  SECTION( "get_column / get_row, vector and pointer overloads" )
  {
    m.resize( 3, 2 );
    for ( std::size_t i{ 0 }; i < 3; ++i )
      for ( std::size_t j{ 0 }; j < 2; ++j ) m( i, j ) = mk<TestType>( static_cast<int>( 10 * i + j ) );
    M const & cm{ m };

    std::vector<TestType> c;
    cm.get_column( std::size_t{ 1 }, c );
    CHECK( c == std::vector<TestType>{ mk<TestType>( 1 ), mk<TestType>( 11 ), mk<TestType>( 21 ) } );
    cm.get_column( 0, c );  // int index: template overload
    CHECK( c == std::vector<TestType>{ mk<TestType>( 0 ), mk<TestType>( 10 ), mk<TestType>( 20 ) } );
    cm.get_column( 1u, c );
    CHECK( c[2] == mk<TestType>( 21 ) );

    std::vector<TestType> r;
    cm.get_row( std::size_t{ 2 }, r );
    CHECK( r == std::vector<TestType>{ mk<TestType>( 20 ), mk<TestType>( 21 ) } );
    cm.get_row( 1, r );  // int index: template overload
    CHECK( r == std::vector<TestType>{ mk<TestType>( 10 ), mk<TestType>( 11 ) } );
    cm.get_row( 0u, r );
    CHECK( r[1] == mk<TestType>( 1 ) );

    std::array<TestType, 3> col{};
    cm.get_column( std::size_t{ 1 }, col.data() );
    CHECK( col[0] == mk<TestType>( 1 ) );
    CHECK( col[1] == mk<TestType>( 11 ) );
    CHECK( col[2] == mk<TestType>( 21 ) );

    std::array<TestType, 2> row{};
    cm.get_row( std::size_t{ 2 }, row.data() );
    CHECK( row[0] == mk<TestType>( 20 ) );
    CHECK( row[1] == mk<TestType>( 21 ) );

    // out of range
    CHECK_THROWS_AS( cm.get_column( std::size_t{ 2 }, c ), std::runtime_error );
    CHECK_THROWS_AS( cm.get_column( 2, c ), std::runtime_error );
    CHECK_THROWS_AS( cm.get_row( std::size_t{ 3 }, r ), std::runtime_error );
    CHECK_THROWS_AS( cm.get_row( 3, r ), std::runtime_error );
    CHECK_THROWS_AS( cm.get_column( std::size_t{ 2 }, col.data() ), std::runtime_error );
    CHECK_THROWS_AS( cm.get_row( std::size_t{ 3 }, row.data() ), std::runtime_error );
    CHECK_THROWS_AS( cm( 3, 0 ), std::runtime_error );
    CHECK_THROWS_AS( m( 0, 2 ), std::runtime_error );
    M const none;
    CHECK_THROWS_AS( none.get_column( std::size_t{ 0 }, c ), std::runtime_error );
    CHECK_THROWS_AS( none.get_row( std::size_t{ 0 }, r ), std::runtime_error );
  }

  SECTION( "info" )
  {
    m.resize( 3, 2 );
    std::string const text{ m.info() };
    CHECK( text.find( "3 x 2" ) != std::string::npos );
    CHECK( text.back() == '\n' );
    std::ostringstream os;
    m.info( os );
    CHECK( os.str() == text );
    M const e;
    CHECK( e.info().find( "0 x 0" ) != std::string::npos );
  }

  SECTION( "equality compares shape and content" )
  {
    M a( 2, 2 );
    M b( 2, 2 );
    CHECK( a == b );
    b( 1, 1 ) = mk<TestType>( 3 );
    CHECK_FALSE( a == b );
    M c( 4, 1 );
    CHECK_FALSE( a == c );  // same storage size, different shape
  }
}

TEST_CASE( "info of an integer matrix does not claim floating point", "[coverage][mat]" )
{
  CHECK( mat_real_type( 2, 2 ).info().find( "floating point" ) != std::string::npos );
  CHECK( mat_complex_type( 2, 2 ).info().find( "complex" ) != std::string::npos );
  CHECK( mat_int_type( 2, 2 ).info().find( "floating" ) == std::string::npos );
  CHECK( mat_long_type( 2, 2 ).info().find( "floating" ) == std::string::npos );
}

// =============================================================================
// typed data pointers
// =============================================================================

namespace
{
  template <typename T, typename Get, typename Check>
  void check_typed_pointer( GC_type const scalar_t, GC_type const vec_t, GC_type const mat_t, Get const & get, Check const & check )
  {
    // scalar
    {
      GenericContainer g{ sample( scalar_t ) };
      T *              p{ get( g ) };
      REQUIRE( p != nullptr );
      CHECK( *p == conv<T>( desc_of( scalar_t, false ).v[0] ) );
      GenericContainer const & cg{ g };
      T const * const          cp{ get( cg ) };
      CHECK( cp == p );
      *p = mk<T>( 41 );
      CHECK( check( g, 0 ) == mk<T>( 41 ) );
    }
    // vector
    {
      GenericContainer g{ sample( vec_t ) };
      T *              p{ get( g ) };
      REQUIRE( p != nullptr );
      GenericContainer const & cg{ g };
      CHECK( get( cg ) == p );
      auto const d{ desc_of( vec_t, false ) };
      for ( std::size_t i{ 0 }; i < d.v.size(); ++i ) CHECK( p[i] == conv<T>( d.v[i] ) );
      p[1] = mk<T>( 42 );
      CHECK( check( g, 1 ) == mk<T>( 42 ) );
    }
    // matrix
    {
      GenericContainer g{ sample( mat_t ) };
      T *              p{ get( g ) };
      REQUIRE( p != nullptr );
      GenericContainer const & cg{ g };
      CHECK( get( cg ) == p );
      auto const d{ desc_of( mat_t, false ) };
      for ( std::size_t i{ 0 }; i < d.v.size(); ++i ) CHECK( p[i] == conv<T>( d.v[i] ) );
      p[3] = mk<T>( 43 );
      CHECK( check( g, 3 ) == mk<T>( 43 ) );
    }
    // every other type throws, for the const and the non const accessor
    for ( int i{ 0 }; i < num_gc_types; ++i )
    {
      GC_type const t{ type_at( i ) };
      if ( t == scalar_t || t == vec_t || t == mat_t ) continue;
      CAPTURE( std::string( to_string( t ) ) );
      GenericContainer g{ sample( t ) };
      CHECK_THROWS_AS( get( g ), std::runtime_error );
      GenericContainer const & cg{ g };
      CHECK_THROWS_AS( get( cg ), std::runtime_error );
    }
  }
}  // namespace

TEST_CASE( "get_int_pointer / get_long_pointer / get_real_pointer / get_complex_pointer", "[coverage][pointer]" )
{
  SECTION( "int" )
  {
    check_typed_pointer<int_type>(
      GC_type::INTEGER, GC_type::VEC_INTEGER, GC_type::MAT_INTEGER,
      []( auto & g ) { return g.get_int_pointer(); },
      []( GenericContainer const & g, std::size_t i ) {
        return g.get_type() == GC_type::INTEGER ? g.get_int() : g.get_type() == GC_type::VEC_INTEGER ? g.get_vec_int()[i] : g.get_mat_int()[i];
      } );
  }
  SECTION( "long" )
  {
    check_typed_pointer<long_type>(
      GC_type::LONG, GC_type::VEC_LONG, GC_type::MAT_LONG,
      []( auto & g ) { return g.get_long_pointer(); },
      []( GenericContainer const & g, std::size_t i ) {
        return g.get_type() == GC_type::LONG ? g.get_long() : g.get_type() == GC_type::VEC_LONG ? g.get_vec_long()[i] : g.get_mat_long()[i];
      } );
  }
  SECTION( "real" )
  {
    check_typed_pointer<real_type>(
      GC_type::REAL, GC_type::VEC_REAL, GC_type::MAT_REAL,
      []( auto & g ) { return g.get_real_pointer(); },
      []( GenericContainer const & g, std::size_t i ) {
        return g.get_type() == GC_type::REAL ? g.get_real() : g.get_type() == GC_type::VEC_REAL ? g.get_vec_real()[i] : g.get_mat_real()[i];
      } );
  }
  SECTION( "complex" )
  {
    check_typed_pointer<Cx>(
      GC_type::COMPLEX, GC_type::VEC_COMPLEX, GC_type::MAT_COMPLEX,
      []( auto & g ) { return g.get_complex_pointer(); },
      []( GenericContainer const & g, std::size_t i ) {
        return g.get_type() == GC_type::COMPLEX ? g.get_complex() : g.get_type() == GC_type::VEC_COMPLEX ? g.get_vec_complex()[i] : g.get_mat_complex()[i];
      } );
  }
}

TEST_CASE( "non const get_complex() on an empty container allocates a zero complex", "[coverage][pointer]" )
{
  GenericContainer g;
  Cx &             z{ g.get_complex() };
  CHECK( g.get_type() == GC_type::COMPLEX );
  CHECK( z == Cx( 0, 0 ) );
  z = Cx( 1, 2 );
  CHECK( std::as_const( g ).get_complex() == Cx( 1, 2 ) );

  GenericContainer s;
  s.set_string( "x" );
  CHECK_THROWS_AS( s.get_complex(), std::runtime_error );
  CHECK( s.get_type() == GC_type::STRING );
}

TEST_CASE( "get_complex_at on a vector that holds a non convertible element throws", "[coverage][errors]" )
{
  GenericContainer vs;
  vs.set_vec_string( vec_string_type{ "a", "b" } );
  CHECK_THROWS_AS( vs.get_complex_at( 0 ), std::runtime_error );
  CHECK( vs.get_type() == GC_type::VEC_STRING );  // untouched

  GenericContainer vp;
  vp.set_vec_pointer( vec_pointer_type{ &g_dummy_a } );
  CHECK_THROWS_AS( vp.get_complex_at( 0 ), std::runtime_error );
  CHECK( vp.get_type() == GC_type::VEC_POINTER );

  GenericContainer vr;
  vr.set_vec_real( vec_real_type{ 1.0, 2.0 } );
  vr.get_complex_at( 1 ) = Cx( 3, 4 );  // real vector is promoted to a complex one
  REQUIRE( vr.get_type() == GC_type::VEC_COMPLEX );
  CHECK( std::as_const( vr ).get_vec_complex()[0] == Cx( 1, 0 ) );
  CHECK( std::as_const( vr ).get_vec_complex()[1] == Cx( 3, 4 ) );

  GenericContainer vv;
  vv.set_vector( 2 );
  vv[0].set_complex( 1, 1 );
  vv.get_complex_at( 1 ) = Cx( 5, 5 );  // generic vector: element 1 is created as a complex
  CHECK( std::as_const( vv )( 1 ).get_complex() == Cx( 5, 5 ) );
  CHECK( std::as_const( vv )( 0 ).get_complex() == Cx( 1, 1 ) );
  vv[0].set_string( "s" );
  CHECK_THROWS_AS( vv.get_complex_at( 0 ), std::runtime_error );
}

// =============================================================================
// get_if_exists, get_map_*
// =============================================================================

TEST_CASE( "get_if_exists for unsigned types and key lists", "[coverage][map]" )
{
  GenericContainer m;
  m["i"].set_int( 7 );
  m["neg"].set_int( -1 );
  m["l"].set_long( 3'000'000'000LL );
  m["huge"].set_long( 5'000'000'000LL );
  m["nl"].set_long( -5 );
  m["r"].set_real( 4.0 );
  m["rf"].set_real( 2.5 );
  m["rn"].set_real( -1.0 );
  m["c"].set_complex( 5.0, 0.0 );
  m["ci"].set_complex( 5.0, 1.0 );
  m["b"].set_bool( true );
  m["s"].set_string( "text" );
  m["v"].set_vec_int( vec_int_type{ 1 } );
  GenericContainer const & cm{ m };

  SECTION( "uint_type" )
  {
    uint_type u{ 123 };
    CHECK( cm.get_if_exists( "i", u ) );
    CHECK( u == 7 );
    CHECK( cm.get_if_exists( "l", u ) );
    CHECK( u == 3'000'000'000U );
    CHECK( cm.get_if_exists( "r", u ) );
    CHECK( u == 4 );
    CHECK( cm.get_if_exists( "c", u ) );
    CHECK( u == 5 );
    CHECK( cm.get_if_exists( "b", u ) );
    CHECK( u == 1 );
    u = 99;
    for ( char const * key : { "neg", "huge", "nl", "rf", "rn", "ci", "s", "v", "missing" } )
    {
      CAPTURE( key );
      CHECK_FALSE( cm.get_if_exists( key, u ) );
      CHECK( u == 99 );  // not written on failure
    }
    CHECK_FALSE( GenericContainer().get_if_exists( "i", u ) );  // not a map
  }

  SECTION( "ulong_type" )
  {
    ulong_type u{ 123 };
    CHECK( cm.get_if_exists( "i", u ) );
    CHECK( u == 7 );
    CHECK( cm.get_if_exists( "huge", u ) );
    CHECK( u == 5'000'000'000ULL );
    CHECK( cm.get_if_exists( "r", u ) );
    CHECK( u == 4 );
    CHECK( cm.get_if_exists( "c", u ) );
    CHECK( u == 5 );
    CHECK( cm.get_if_exists( "b", u ) );
    CHECK( u == 1 );
    u = 99;
    for ( char const * key : { "neg", "nl", "rf", "rn", "ci", "s", "v", "missing" } )
    {
      CAPTURE( key );
      CHECK_FALSE( cm.get_if_exists( key, u ) );
      CHECK( u == 99 );
    }
    CHECK_FALSE( GenericContainer().get_if_exists( "i", u ) );
  }

  SECTION( "list of alternative keys" )
  {
    bool flag{ false };
    CHECK( cm.get_if_exists( vec_string_type{ "none", "b" }, flag ) );
    CHECK( flag );
    flag = false;
    CHECK_FALSE( cm.get_if_exists( vec_string_type{ "none", "i", "s" }, flag ) );  // present but not a bool
    CHECK_FALSE( flag );
    CHECK_FALSE( cm.get_if_exists( vec_string_type{}, flag ) );
    CHECK_FALSE( GenericContainer().get_if_exists( vec_string_type{ "b" }, flag ) );

    int_type iv{ 0 };
    CHECK( cm.get_if_exists( vec_string_type{ "none", "i" }, iv ) );  // template overload
    CHECK( iv == 7 );
    string_type sv;
    CHECK( cm.get_if_exists( vec_string_type{ "none", "s" }, sv ) );
    CHECK( sv == "text" );
  }
}

namespace
{
  GenericContainer make_typed_map()
  {
    GenericContainer m;
    m["flag"].set_bool( true );
    m["int"].set_int( 3 );
    m["real"].set_real( 2.5 );
    m["str"].set_string( "hello" );
    m["vr"].set_vec_real( vec_real_type{ 1.0, 2.0 } );
    m["vc"].set_vec_complex( vec_complex_type{ Cx( 1, 2 ) } );
    m["vs"].set_vec_string( vec_string_type{ "a", "b" } );
    return m;
  }
}  // namespace

TEST_CASE( "get_map_* with a list of alternative keys", "[coverage][map]" )
{
  GenericContainer const m{ make_typed_map() };
  using IL = std::initializer_list<std::string>;
  std::string const miss1{ "miss1" };
  std::string const miss2{ "miss2" };

  SECTION( "initializer_list form: first existing key of the right type wins" )
  {
    CHECK( m.get_map_bool( IL{ miss1, "int", "flag" } ) == true );
    CHECK( m.get_map_int( IL{ miss1, "str", "int" } ) == 3 );
    CHECK( m.get_map_number( IL{ miss1, "str", "real" } ) == 2.5 );
    CHECK( m.get_map_number( IL{ "int", "real" } ) == 3.0 );  // integers are numbers too
    CHECK( m.get_map_string( IL{ miss1, "int", "str" } ) == "hello" );
    CHECK( m.get_map_vec_real( IL{ miss1, "vc", "vr" } ) == vec_real_type{ 1.0, 2.0 } );
    CHECK( m.get_map_vec_complex( IL{ miss1, "vr", "vc" } ) == vec_complex_type{ Cx( 1, 2 ) } );
    CHECK( m.get_map_vec_string( IL{ miss1, "vr", "vs" } ) == vec_string_type{ "a", "b" } );
  }

  SECTION( "initializer_list form: no key of the right type throws" )
  {
    CHECK_THROWS_AS( m.get_map_bool( IL{ miss1, "int" } ), std::runtime_error );
    CHECK_THROWS_AS( m.get_map_int( IL{ miss1, "str" } ), std::runtime_error );
    CHECK_THROWS_AS( m.get_map_number( IL{ miss1, "str" } ), std::runtime_error );
    CHECK_THROWS_AS( m.get_map_string( IL{ miss1, "int" } ), std::runtime_error );
    CHECK_THROWS_AS( m.get_map_vec_real( IL{ miss1, "vs" } ), std::runtime_error );
    CHECK_THROWS_AS( m.get_map_vec_complex( IL{ miss1, "vr" } ), std::runtime_error );
    CHECK_THROWS_AS( m.get_map_vec_string( IL{ miss1, "vr" } ), std::runtime_error );
    CHECK_THROWS_AS( m.get_map_bool( IL{ miss1, miss2 } ), std::runtime_error );
    std::string const msg{ message_of( [&] { static_cast<void>( m.get_map_number( IL{ miss1, miss2 } ) ); } ) };
    CHECK( msg.find( "miss1" ) != std::string::npos );
    CHECK( msg.find( "miss2" ) != std::string::npos );
  }

  SECTION( "vector of keys form" )
  {
    auto const k = []( char const * a ) { return vec_string_type{ "miss1", a }; };
    CHECK( m.get_map_bool( k( "flag" ), "ctx" ) == true );
    CHECK( m.get_map_int( k( "int" ), "ctx" ) == 3 );
    CHECK( m.get_map_number( k( "real" ), "ctx" ) == 2.5 );
    CHECK( m.get_map_number( k( "int" ), "ctx" ) == 3.0 );
    CHECK( m.get_map_string( k( "str" ), "ctx" ) == "hello" );
    CHECK( m.get_map_vec_real( k( "vr" ), "ctx" ) == vec_real_type{ 1.0, 2.0 } );
    CHECK( m.get_map_vec_complex( k( "vc" ), "ctx" ) == vec_complex_type{ Cx( 1, 2 ) } );
    CHECK( m.get_map_vec_string( k( "vs" ), "ctx" ) == vec_string_type{ "a", "b" } );
    CHECK( m.get_map_number( k( "real" ) ) == 2.5 );  // default `where`
  }

  SECTION( "vector of keys form: errors carry the context" )
  {
    vec_string_type const none{ "miss1", "miss2" };
    CHECK_THROWS_AS( m.get_map_bool( none, "ctx" ), std::runtime_error );
    CHECK_THROWS_AS( m.get_map_int( none, "ctx" ), std::runtime_error );
    CHECK_THROWS_AS( m.get_map_number( none, "ctx" ), std::runtime_error );
    CHECK_THROWS_AS( m.get_map_string( none, "ctx" ), std::runtime_error );
    CHECK_THROWS_AS( m.get_map_vec_real( none, "ctx" ), std::runtime_error );
    CHECK_THROWS_AS( m.get_map_vec_complex( none, "ctx" ), std::runtime_error );
    CHECK_THROWS_AS( m.get_map_vec_string( none, "ctx" ), std::runtime_error );
    CHECK( message_of( [&] { static_cast<void>( m.get_map_string( none, "ctx" ) ); } ).find( "ctx" ) != std::string::npos );

    // key found but of the wrong type
    CHECK_THROWS_AS( m.get_map_bool( vec_string_type{ "int" }, "ctx" ), std::runtime_error );
    CHECK_THROWS_AS( m.get_map_number( vec_string_type{ "str" }, "ctx" ), std::runtime_error );
    CHECK_THROWS_AS( m.get_map_string( vec_string_type{ "int" }, "ctx" ), std::runtime_error );
    CHECK_THROWS_AS( m.get_map_vec_real( vec_string_type{ "vs" }, "ctx" ), std::runtime_error );
    CHECK_THROWS_AS( m.get_map_vec_complex( vec_string_type{ "vr" }, "ctx" ), std::runtime_error );
    CHECK_THROWS_AS( m.get_map_vec_string( vec_string_type{ "vr" }, "ctx" ), std::runtime_error );

    // not a map at all
    GenericContainer const not_map;
    CHECK_THROWS_AS( not_map.get_map_number( none, "ctx" ), std::runtime_error );
    CHECK_THROWS_AS( not_map.get_map_number( "int", "ctx" ), std::runtime_error );
  }
}

TEST_CASE( "get_value<float>", "[coverage][get_value]" )
{
  float f{ -1.0f };

  GenericContainer g;
  g.set_bool( true );
  g.get_value<float>( f, "ctx" );
  CHECK( f == 1.0f );
  g.set_int( -3 );
  g.get_value<float>( f );
  CHECK( f == -3.0f );
  g.set_long( 1LL << 40 );
  g.get_value<float>( f );
  CHECK( f == static_cast<float>( 1LL << 40 ) );
  g.set_real( 0.5 );
  g.get_value<float>( f );
  CHECK( f == 0.5f );
  g.set_real( 0.1 );
  g.get_value<float>( f );
  CHECK( f == static_cast<float>( 0.1 ) );
  g.set_complex( 2.5, 0.0 );
  g.get_value<float>( f );
  CHECK( f == 2.5f );

  f = 77.0f;
  g.set_complex( 2.5, 1.0 );
  CHECK_THROWS_AS( g.get_value<float>( f, "ctx" ), std::runtime_error );
  CHECK( f == 77.0f );
  for ( int i{ 0 }; i < num_gc_types; ++i )
  {
    GC_type const t{ type_at( i ) };
    if ( t == GC_type::BOOL || t == GC_type::INTEGER || t == GC_type::LONG || t == GC_type::REAL || t == GC_type::COMPLEX ) continue;
    CAPTURE( std::string( to_string( t ) ) );
    GenericContainer s{ sample( t ) };
    CHECK_THROWS_AS( s.get_value<float>( f, "ctx" ), std::runtime_error );
    CHECK( f == 77.0f );
  }
}

// =============================================================================
// serialize into a vector
// =============================================================================

TEST_CASE( "serialize( vector<uint8_t>& ) round trip", "[coverage][serialize]" )
{
  GenericContainer gc;
  gc["bool"].set_bool( true );
  gc["int"].set_int( -5 );
  gc["long"].set_long( 1LL << 45 );
  gc["real"].set_real( 0.1 );
  gc["cplx"].set_complex( 1.0, -2.0 );
  gc["str"].set_string( "text" );
  gc["vb"].set_vec_bool( vec_bool_type{ true, false, true } );
  gc["vi"].set_vec_int( vec_int_type{ 1, 2, 3 } );
  gc["vr"].set_vec_real( vec_real_type{ 1.5, 2.5 } );
  gc["vc"].set_vec_complex( vec_complex_type{ Cx( 1, 2 ) } );
  gc["vs"].set_vec_string( vec_string_type{ "a", "bb" } );
  gc["mi"].set_mat_int( as_mat<int_type>( desc_of( GC_type::MAT_INTEGER, true ) ) );
  gc["mc"].set_mat_complex( as_mat<Cx>( desc_of( GC_type::MAT_COMPLEX, false ) ) );
  gc["list"].set_vector( 2 );
  gc["list"][0].set_int( 1 );
  gc["list"][1].set_string( "x" );

  std::vector<uint8_t> buffer( 3, 0xEE );  // garbage that must be overwritten and resized
  int32_t const        written{ gc.serialize( buffer ) };
  CHECK( written == gc.mem_size() );
  CHECK( buffer.size() == static_cast<std::size_t>( written ) );

  // same bytes as the raw pointer version
  std::vector<uint8_t> raw( static_cast<std::size_t>( gc.mem_size() ) );
  CHECK( gc.serialize( static_cast<int32_t>( raw.size() ), raw.data() ) == written );
  CHECK( raw == buffer );

  GenericContainer back;
  back.de_serialize( buffer );
  CHECK( gc_equal( back, gc ) );

  // empty container
  GenericContainer     empty;
  std::vector<uint8_t> eb{ 1, 2, 3, 4, 5, 6, 7, 8, 9 };
  CHECK( empty.serialize( eb ) == empty.mem_size() );
  CHECK( eb.size() == static_cast<std::size_t>( empty.mem_size() ) );
  GenericContainer eback;
  eback.set_int( 3 );
  eback.de_serialize( eb );
  CHECK( eback.empty() );

  // a truncated buffer is rejected
  std::vector<uint8_t> cut( buffer.begin(), buffer.begin() + static_cast<std::ptrdiff_t>( buffer.size() / 2 ) );
  GenericContainer     broken;
  CHECK_THROWS_AS( broken.de_serialize( cut ), std::runtime_error );
}

// =============================================================================
// table writers
// =============================================================================

TEST_CASE( "writeTable / writeTableFormatted (deprecated names)", "[coverage][tables]" )
{
  vec_string_type const headers{ "x", "y" };

  GenericContainer cols;
  cols.set_vector( 2 );
  cols[0].set_vec_real( vec_real_type{ 1.0, 2.5, -3.0 } );
  cols[1].set_vec_int( vec_int_type{ 10, 20, 30 } );
  vector_type const & data{ std::as_const( cols ).get_vector() };

  mat_real_type mat( 3, 2 );
  for ( std::size_t i{ 0 }; i < 3; ++i )
  {
    mat( i, 0 ) = data[0].get_number_at( i );
    mat( i, 1 ) = data[1].get_number_at( i );
  }

  SECTION( "plain tables, vector of columns and matrix, default and custom delimiter" )
  {
    std::ostringstream a;
    writeTable( headers, data, a );
    CHECK( a.str() == "x\ty\n1\t10\n2.5\t20\n-3\t30\n" );

    std::ostringstream b;
    writeTable( headers, data, b, ';' );
    CHECK( b.str() == "x;y\n1;10\n2.5;20\n-3;30\n" );

    std::ostringstream c;
    writeTable( headers, mat, c, ',' );
    CHECK( c.str() == "x,y\n1,10\n2.5,20\n-3,30\n" );

    std::ostringstream d;
    writeTable( headers, mat, d );
    CHECK( d.str() == "x\ty\n1\t10\n2.5\t20\n-3\t30\n" );

    // same output as the new names
    std::ostringstream e;
    write_table( headers, data, e );
    CHECK( e.str() == a.str() );
  }

  SECTION( "formatted tables: headers padded to width 8, rule line of dashes" )
  {
    std::ostringstream a;
    writeTableFormatted( headers, data, a );
    std::ostringstream b;
    writeTableFormatted( headers, mat, b );
    CHECK( a.str() == b.str() );

    std::string const rule( 17, '-' );
    CHECK(
      a.str() ==
      "       x        y\n" + rule + "\n       1       10\n     2.5       20\n      -3       30\n" + rule + "\n" );
  }

  SECTION( "the column width follows the longest header, clamped to [8, 20]; longer headers are not cut" )
  {
    std::ostringstream a;
    writeTableFormatted( vec_string_type{ "123456789012", "k" }, mat, a );  // width 12
    CHECK( a.str().find( '\n' ) == 12 + 1 + 12 );
    std::ostringstream b;
    writeTableFormatted( vec_string_type{ "a_header_of_25_characters", "k" }, mat, b );  // width clamped to 20
    CHECK( b.str().find( '\n' ) == 25 + 1 + 20 );
    CHECK( b.str().find( "a_header_of_25_characters" ) == 0 );
  }

  SECTION( "empty tables write nothing, bad shapes throw" )
  {
    std::ostringstream o;
    writeTable( vec_string_type{}, vector_type{}, o );
    writeTableFormatted( vec_string_type{}, vector_type{}, o );
    writeTable( vec_string_type{}, mat_real_type{}, o );
    writeTableFormatted( vec_string_type{}, mat_real_type{}, o );
    CHECK( o.str().empty() );

    CHECK_THROWS_AS( writeTable( vec_string_type{ "only" }, data, o ), std::runtime_error );
    CHECK_THROWS_AS( writeTableFormatted( vec_string_type{ "only" }, data, o ), std::runtime_error );
    CHECK_THROWS_AS( writeTable( vec_string_type{ "only" }, mat, o ), std::runtime_error );
    CHECK_THROWS_AS( writeTableFormatted( vec_string_type{ "only" }, mat, o ), std::runtime_error );

    GenericContainer ragged;
    ragged.set_vector( 2 );
    ragged[0].set_vec_real( vec_real_type{ 1, 2 } );
    ragged[1].set_vec_real( vec_real_type{ 1 } );
    CHECK_THROWS_AS( writeTable( headers, std::as_const( ragged ).get_vector(), o ), std::runtime_error );

    GenericContainer scalar_col;
    scalar_col.set_vector( 2 );
    scalar_col[0].set_vec_real( vec_real_type{ 1 } );
    scalar_col[1].set_real( 1.0 );
    CHECK_THROWS_AS( writeTable( headers, std::as_const( scalar_col ).get_vector(), o ), std::runtime_error );
    CHECK( o.str().empty() );  // validation happens before anything is written
  }
}

// =============================================================================
// JSON / YAML / TOML free functions
// =============================================================================

TEST_CASE( "GC_to_JSON and JSON_to_GC: string, stream and chunk overloads", "[coverage][json]" )
{
  GenericContainer gc;
  gc["name"].set_string( "gc" );
  gc["n"].set_int( 3 );
  gc["x"].set_real( 0.5 );
  gc["flag"].set_bool( true );
  gc["v"].set_vec_real( vec_real_type{ 1.5, 2.5 } );
  gc["sub"]["k"].set_string( "v" );

  std::string text;
  GC_to_JSON( gc, text );
  CHECK_FALSE( text.empty() );
  CHECK( text == gc.to_json() );

  std::ostringstream os;
  GC_to_JSON( gc, os );
  CHECK( os.str() == text );

  vec_string_type chunks{ "stale", "chunks" };
  GC_to_JSON( gc, chunks );
  REQUIRE( chunks.size() == 1 );
  CHECK( chunks[0] == text );

  auto const check_back = []( GenericContainer const & back ) {
    REQUIRE( back.get_type() == GC_type::MAP );
    CHECK( back.get_map_string( "name" ) == "gc" );
    CHECK( back.get_map_int( "n" ) == 3 );
    CHECK( back.get_map_number( "x" ) == 0.5 );
    CHECK( back.get_map_bool( "flag" ) == true );
    CHECK( back.get_map_vec_real( "v" ) == vec_real_type{ 1.5, 2.5 } );
    CHECK( back( "sub" ).get_map_string( "k" ) == "v" );
  };

  SECTION( "from a string" )
  {
    GenericContainer back;
    back.set_int( 99 );  // must be cleared first
    REQUIRE( JSON_to_GC( text, back ) );
    check_back( back );
  }
  SECTION( "from a stream" )
  {
    GenericContainer back;
    back.set_int( 99 );
    std::istringstream in( text );
    REQUIRE( JSON_to_GC( in, back ) );
    check_back( back );
  }
  SECTION( "from chunks that split the text anywhere" )
  {
    GenericContainer back;
    back.set_int( 99 );
    auto const      mid{ text.size() / 2 };
    vec_string_type parts{ text.substr( 0, 3 ), text.substr( 3, mid - 3 ), text.substr( mid ) };
    REQUIRE( JSON_to_GC( parts, back ) );
    check_back( back );
  }
  SECTION( "malformed input is reported by the return value" )
  {
    GenericContainer back;
    CHECK_FALSE( JSON_to_GC( std::string( "{ \"a\": [1, 2" ), back ) );
    std::istringstream bad( "{ nope" );
    CHECK_FALSE( JSON_to_GC( bad, back ) );
    CHECK_FALSE( JSON_to_GC( vec_string_type{ "{ \"a\"", ": }" }, back ) );
  }
  SECTION( "file_JSON_to_GC" )
  {
    auto const path{ temp_file( "gc_cov_json" ) };
    {
      std::ofstream f( path );
      REQUIRE( f.good() );
      f << text;
    }
    GenericContainer back;
    back.set_int( 99 );
    bool const ok{ file_JSON_to_GC( path.string(), back ) };
    std::filesystem::remove( path );
    REQUIRE( ok );
    check_back( back );

    GenericContainer none;
    CHECK_FALSE( file_JSON_to_GC( path.string(), none ) );  // the file is gone
    // a file with garbage content
    {
      std::ofstream f( path );
      f << "[1, 2,";
    }
    CHECK_FALSE( file_JSON_to_GC( path.string(), none ) );
    std::filesystem::remove( path );
  }
}

TEST_CASE( "YAML_to_GC and TOML_to_GC: stream and string overloads", "[coverage][yaml][toml]" )
{
  SECTION( "YAML" )
  {
    std::string const yaml{ "a: 1\nb:\n  - 1.5\n  - 2.5\nc:\n  d: true\ns: text\n" };
    auto const        check_back = []( GenericContainer const & back ) {
      REQUIRE( back.get_type() == GC_type::MAP );
      CHECK( back.get_map_int( "a" ) == 1 );
      CHECK( back.get_map_vec_real( "b" ) == vec_real_type{ 1.5, 2.5 } );
      CHECK( back( "c" ).get_map_bool( "d" ) == true );
      CHECK( back.get_map_string( "s" ) == "text" );
    };
    GenericContainer from_string;
    from_string.set_int( 99 );
    REQUIRE( YAML_to_GC( yaml, from_string ) );
    check_back( from_string );

    GenericContainer from_stream;
    from_stream.set_int( 99 );
    std::istringstream in( yaml );
    REQUIRE( YAML_to_GC( in, from_stream ) );
    check_back( from_stream );
    CHECK( gc_equal( from_stream, from_string ) );

    GenericContainer bad;
    CHECK_FALSE( YAML_to_GC( std::string( "a: [1, 2\nb: {" ), bad ) );
    std::istringstream bad_in( "a: [1, 2\nb: {" );
    CHECK_FALSE( YAML_to_GC( bad_in, bad ) );
  }

  SECTION( "TOML" )
  {
    std::string const toml{ "a = 1\nb = [1.5, 2.5]\ns = \"text\"\n[c]\nd = true\n" };
    auto const        check_back = []( GenericContainer const & back ) {
      REQUIRE( back.get_type() == GC_type::MAP );
      CHECK( back.get_map_int( "a" ) == 1 );
      CHECK( back.get_map_vec_real( "b" ) == vec_real_type{ 1.5, 2.5 } );
      CHECK( back( "c" ).get_map_bool( "d" ) == true );
      CHECK( back.get_map_string( "s" ) == "text" );
    };
    GenericContainer from_string;
    from_string.set_int( 99 );
    REQUIRE( TOML_to_GC( toml, from_string ) );
    check_back( from_string );

    GenericContainer from_stream;
    from_stream.set_int( 99 );
    std::istringstream in( toml );
    REQUIRE( TOML_to_GC( in, from_stream ) );
    check_back( from_stream );
    CHECK( gc_equal( from_stream, from_string ) );

    GenericContainer bad;
    CHECK_FALSE( TOML_to_GC( std::string( "a = = 1\n[" ), bad ) );
    std::istringstream bad_in( "a = = 1\n[" );
    CHECK_FALSE( TOML_to_GC( bad_in, bad ) );
  }
}

TEST_CASE( "to_yaml of every vector and matrix type (flow sequences)", "[coverage][yaml]" )
{
  auto const yaml_of = []( GenericContainer const & g ) {
    std::ostringstream os;
    g.to_yaml( os );
    return os.str();
  };

  SECTION( "vectors" )
  {
    CHECK( yaml_of( sample( GC_type::VEC_BOOL ) ) == "[ true, false, true ]\n" );
    CHECK( yaml_of( sample( GC_type::VEC_INTEGER ) ) == "[ 1, -2, 3 ]\n" );
    CHECK( yaml_of( sample( GC_type::VEC_LONG ) ) == "[ 4, -5, 6 ]\n" );
    CHECK( yaml_of( sample( GC_type::VEC_REAL ) ) == "[ 1.5, -2.5, 3.5 ]\n" );
    CHECK( yaml_of( sample( GC_type::VEC_COMPLEX ) ) == "[ { $complex: [ 1.0, 2.0 ] }, { $complex: [ 3.0, -4.0 ] } ]\n" );
    CHECK( yaml_of( sample( GC_type::VEC_STRING ) ) == "[ \"a\", \"b\" ]\n" );
  }

  SECTION( "empty vectors are written as []" )
  {
    for ( GC_type const t :
          { GC_type::VEC_BOOL, GC_type::VEC_INTEGER, GC_type::VEC_LONG, GC_type::VEC_REAL, GC_type::VEC_COMPLEX, GC_type::VEC_STRING,
            GC_type::VEC_POINTER, GC_type::VECTOR } )
    {
      CAPTURE( std::string( to_string( t ) ) );
      GenericContainer g;
      switch ( t )
      {
        case GC_type::VEC_BOOL: g.set_vec_bool(); break;
        case GC_type::VEC_INTEGER: g.set_vec_int(); break;
        case GC_type::VEC_LONG: g.set_vec_long(); break;
        case GC_type::VEC_REAL: g.set_vec_real(); break;
        case GC_type::VEC_COMPLEX: g.set_vec_complex(); break;
        case GC_type::VEC_STRING: g.set_vec_string(); break;
        case GC_type::VEC_POINTER: g.set_vec_pointer(); break;
        default: g.set_vector(); break;
      }
      CHECK( yaml_of( g ) == "[]\n" );
    }
    GenericContainer m;
    m.set_map();
    CHECK( yaml_of( m ) == "{}\n" );
  }

  SECTION( "matrices are written as a sequence of columns" )
  {
    CHECK( yaml_of( sample( GC_type::MAT_INTEGER ) ) == "\n- [ 1, 2 ]\n- [ -3, 4 ]\n" );
    CHECK( yaml_of( sample( GC_type::MAT_LONG ) ) == "\n- [ 5, 6 ]\n- [ -7, 8 ]\n" );
    CHECK( yaml_of( sample( GC_type::MAT_REAL ) ) == "\n- [ 0.5, -1.5 ]\n- [ 2.5, -3.5 ]\n" );
    CHECK(
      yaml_of( sample( GC_type::MAT_COMPLEX ) ) ==
      "\n- [ { $complex: [ 1.0, 1.0 ] }, { $complex: [ 2.0, -2.0 ] } ]\n- [ { $complex: [ 3.0, 3.0 ] }, { $complex: [ 4.0, -4.0 ] } ]\n" );
  }

  SECTION( "matrices without entries keep their shape in a tag" )
  {
    GenericContainer g;
    g.set_mat_int( 0, 3 );
    CHECK( yaml_of( g ) == "{ $mat_integer: [ 0, 3 ] }\n" );
    g.set_mat_long( 2, 0 );
    CHECK( yaml_of( g ) == "{ $mat_long: [ 2, 0 ] }\n" );
    g.set_mat_real( 0, 0 );
    CHECK( yaml_of( g ) == "{ $mat_real: [ 0, 0 ] }\n" );
    g.set_mat_complex( 1, 0 );
    CHECK( yaml_of( g ) == "{ $mat_complex: [ 1, 0 ] }\n" );
  }

  SECTION( "scalars, pointers, nested containers" )
  {
    CHECK( yaml_of( GenericContainer() ) == "null\n" );
    CHECK( yaml_of( sample( GC_type::BOOL ) ) == "true\n" );
    CHECK( yaml_of( sample( GC_type::INTEGER ) ) == "7\n" );
    CHECK( yaml_of( sample( GC_type::LONG ) ) == "8\n" );
    CHECK( yaml_of( sample( GC_type::REAL ) ) == "2.5\n" );
    CHECK( yaml_of( sample( GC_type::COMPLEX ) ) == "{ $complex: [ 2.5, 1.5 ] }\n" );
    CHECK( yaml_of( sample( GC_type::STRING ) ) == "\"str\"\n" );

    std::string const p{ yaml_of( sample( GC_type::POINTER ) ) };
    CHECK( p.size() > 4 );
    CHECK( p.front() == '"' );
    CHECK( p.find( "0x" ) == 1 );
    std::string const vp{ yaml_of( sample( GC_type::VEC_POINTER ) ) };
    CHECK( vp.front() == '\n' );
    CHECK( vp.find( "- \"0x" ) != std::string::npos );

    GenericContainer g;
    g["vec"].set_vec_int( vec_int_type{ 1, 2 } );
    g["mat"].set_mat_int( as_mat<int_type>( desc_of( GC_type::MAT_INTEGER, true ) ) );
    g["list"].set_vector( 1 );
    g["list"][0].set_vec_real( vec_real_type{ 0.5 } );
    std::string const nested{ yaml_of( g ) };
    CHECK( nested.find( "\nvec: [ 1, 2 ]\n" ) != std::string::npos );
    CHECK( nested.find( "- [ 0.5 ]\n" ) != std::string::npos );
    CHECK( nested.find( "  - [ 1, 2 ]\n  - [ 3, 4 ]\n" ) != std::string::npos );
    GenericContainer back;
    REQUIRE( YAML_to_GC( nested, back ) );
    // a sequence of sequences is read back as a matrix (columns), flow sequences of numbers as vectors
    GenericContainer const & cb{ back };
    REQUIRE( cb.exists( "vec" ) );
    REQUIRE( cb.exists( "mat" ) );
    CHECK( cb( "vec" ).get_num_elements() == 2 );
    CHECK( cb( "mat" ).get_type() == GC_type::MAT_INTEGER );
    CHECK( cb( "mat" ).get_mat_int() == as_mat<int_type>( desc_of( GC_type::MAT_INTEGER, true ) ) );
    CHECK( cb( "list" ).get_num_elements() == 1 );
  }

  SECTION( "round trip through YAML_to_GC" )
  {
    for ( GC_type const t :
          { GC_type::VEC_BOOL, GC_type::VEC_INTEGER, GC_type::VEC_REAL, GC_type::VEC_COMPLEX, GC_type::VEC_STRING, GC_type::MAT_INTEGER,
            GC_type::MAT_REAL, GC_type::MAT_COMPLEX } )
    {
      CAPTURE( std::string( to_string( t ) ) );
      GenericContainer wrap;
      wrap["data"] = sample( t );
      std::string text;
      REQUIRE( GC_to_YAML( wrap, text ) );
      GenericContainer back;
      REQUIRE( YAML_to_GC( text, back ) );
      REQUIRE( back.exists( "data" ) );
      GenericContainer const & d{ std::as_const( back )( "data" ) };
      CHECK( d.get_num_elements() == sample( t ).get_num_elements() );
      CHECK( gc_equal( back, wrap ) );
    }
  }
}

// =============================================================================
// C API
// =============================================================================

TEST_CASE( "C API: GC_dump and GC_print_content_types", "[coverage][capi]" )
{
  CContainer c( "cov_dump" );
  CHECK( GC_dump() == 0 );  // empty container
  CHECK( GC_print_content_types() == 0 );
  REQUIRE( GC_set_int( 5 ) == 0 );
  CHECK( GC_dump() == 0 );
  CHECK( GC_print_content_types() == 0 );
  REQUIRE( GC_set_map() == 0 );
  REQUIRE( GC_push_map_position( "k" ) == 0 );
  REQUIRE( GC_set_real( 2.5 ) == 0 );
  REQUIRE( GC_reset_head() == 0 );
  CHECK( GC_dump() == 0 );
  CHECK( GC_print_content_types() == 0 );

  c.root()["m"].set_mat_real( 2, 2 );
  c.root()["s"].set_vec_string( vec_string_type{ "a" } );
  CHECK( GC_dump() == 0 );
  CHECK( GC_print_content_types() == 0 );
}

TEST_CASE( "C API: GC_push_bool and GC_push_complex2", "[coverage][capi]" )
{
  SECTION( "push on an empty element starts a vector" )
  {
    CContainer c( "cov_push_bool" );
    CHECK( GC_push_bool( 1 ) == 0 );
    CHECK( GC_push_bool( 0 ) == 0 );
    CHECK( GC_push_bool( 17 ) == 0 );  // any nonzero value is true
    CHECK( GC_get_type() == GC_TYPE_VEC_BOOL );
    CHECK( c.root().get_vec_bool() == vec_bool_type{ true, false, true } );
    CHECK( GC_get_bool_at_pos( 0 ) == 1 );
    CHECK( GC_get_bool_at_pos( 1 ) == 0 );
    CHECK( GC_get_bool_at_pos( 2 ) == 1 );
  }
  SECTION( "complex numbers" )
  {
    CContainer c( "cov_push_cplx" );
    CHECK( GC_push_complex2( 1.5, -2.5 ) == 0 );
    CHECK( GC_push_complex2( -0.25, 4.0 ) == 0 );
    CHECK( GC_get_type() == GC_TYPE_VEC_COMPLEX );
    CHECK( c.root().get_vec_complex() == vec_complex_type{ Cx( 1.5, -2.5 ), Cx( -0.25, 4.0 ) } );
    CHECK( GC_get_complex_real_at_pos( 0 ) == 1.5 );
    CHECK( GC_get_complex_imag_at_pos( 0 ) == -2.5 );
    CHECK( GC_get_complex_real_at_pos( 1 ) == -0.25 );
    CHECK( GC_get_complex_imag_at_pos( 1 ) == 4.0 );
    c_complex_type const z{ 7.0, 8.0 };
    CHECK( GC_push_complex( &z ) == 0 );
    CHECK( c.root().get_vec_complex().back() == Cx( 7.0, 8.0 ) );
  }
  SECTION( "push into a generic vector and promotion of numeric vectors" )
  {
    CContainer c( "cov_push_gen" );
    REQUIRE( GC_set_vector( 0 ) == 0 );
    CHECK( GC_push_bool( 1 ) == 0 );
    CHECK( GC_push_complex2( 1.0, 2.0 ) == 0 );
    REQUIRE( c.root().get_type() == GC_type::VECTOR );
    CHECK( std::as_const( c.root() )( 0 ).get_bool() == true );
    CHECK( std::as_const( c.root() )( 1 ).get_complex() == Cx( 1.0, 2.0 ) );

    REQUIRE( GC_set_vector_of_int( nullptr, 0 ) == 0 );
    CHECK( GC_push_int( 3 ) == 0 );
    CHECK( GC_push_complex2( 0.5, 0.5 ) == 0 );  // vector of int promoted to a vector of complex
    CHECK( GC_get_type() == GC_TYPE_VEC_COMPLEX );
    CHECK( c.root().get_vec_complex() == vec_complex_type{ Cx( 3, 0 ), Cx( 0.5, 0.5 ) } );
  }
  SECTION( "wrong element type and no active container fail with a message" )
  {
    {
      CContainer c( "cov_push_err" );
      REQUIRE( GC_set_string( "text" ) == 0 );
      CHECK( GC_push_bool( 1 ) != 0 );
      CHECK( std::string( GC_last_error() ).size() > 0 );
      CHECK( GC_push_complex2( 1.0, 2.0 ) != 0 );
      CHECK( GC_get_type() == GC_TYPE_STRING );  // untouched
      REQUIRE( GC_set_map() == 0 );
      CHECK( GC_push_bool( 1 ) != 0 );
      CHECK( GC_push_complex2( 1.0, 2.0 ) != 0 );
    }
    no_active_container();
    CHECK( GC_push_bool( 1 ) != 0 );
    CHECK( std::string( GC_last_error() ) == "no active container" );
    CHECK( GC_push_complex2( 1.0, 2.0 ) != 0 );
    CHECK( GC_dump() != 0 );
    CHECK( GC_print_content_types() != 0 );
    CHECK( std::string( GC_last_error() ) == "no active container" );
  }
}

// =============================================================================
// small helpers
// =============================================================================

TEST_CASE( "GC_details::is_zero0", "[coverage][details]" )
{
  using GC_details::is_zero0;
  CHECK( is_zero0( 0.0 ) );
  CHECK( is_zero0( -0.0 ) );
  CHECK( is_zero0( std::numeric_limits<double>::denorm_min() ) );
  CHECK( is_zero0( -std::numeric_limits<double>::denorm_min() ) );
  CHECK_FALSE( is_zero0( std::numeric_limits<double>::min() ) );
  CHECK_FALSE( is_zero0( 1e-300 ) );
  CHECK_FALSE( is_zero0( 1.0 ) );
  CHECK_FALSE( is_zero0( -1.0 ) );
  CHECK_FALSE( is_zero0( std::numeric_limits<double>::infinity() ) );
  CHECK_FALSE( is_zero0( -std::numeric_limits<double>::infinity() ) );
  CHECK_FALSE( is_zero0( std::numeric_limits<double>::quiet_NaN() ) );
}

// =============================================================================
// promote_to_*: every target from every source type
// =============================================================================

TEST_CASE( "promote_to_int / long / real / complex from every source type", "[coverage][promote]" )
{
  SECTION( "promote_to_int" )
  {
    run_promote(
      "promote_to_int", &GenericContainer::promote_to_int,
      { GC_type::NOTYPE, GC_type::BOOL, GC_type::INTEGER },
      []( GC_type, Desc const & d ) { GenericContainer g; g.set_int( conv<int_type>( d.v[0] ) ); return g; } );
  }
  SECTION( "promote_to_long" )
  {
    run_promote(
      "promote_to_long", &GenericContainer::promote_to_long,
      { GC_type::NOTYPE, GC_type::BOOL, GC_type::INTEGER, GC_type::LONG },
      []( GC_type, Desc const & d ) { GenericContainer g; g.set_long( conv<long_type>( d.v[0] ) ); return g; } );
  }
  SECTION( "promote_to_real" )
  {
    run_promote(
      "promote_to_real", &GenericContainer::promote_to_real,
      { GC_type::NOTYPE, GC_type::BOOL, GC_type::INTEGER, GC_type::LONG, GC_type::REAL },
      []( GC_type, Desc const & d ) { GenericContainer g; g.set_real( conv<real_type>( d.v[0] ) ); return g; } );
  }
  SECTION( "promote_to_complex: scalars to a complex, numeric vectors to a vector of complex" )
  {
    run_promote(
      "promote_to_complex", &GenericContainer::promote_to_complex,
      { GC_type::NOTYPE, GC_type::BOOL, GC_type::INTEGER, GC_type::LONG, GC_type::REAL, GC_type::COMPLEX, GC_type::VEC_BOOL,
        GC_type::VEC_INTEGER, GC_type::VEC_LONG, GC_type::VEC_REAL, GC_type::VEC_COMPLEX },
      []( GC_type, Desc const & d ) {
        GenericContainer g;
        if ( d.nr == 1 && d.nc == 1 )
          g.set_complex( d.v[0] );
        else
          g.set_vec_complex( as_vec<Cx>( d ) );
        return g;
      } );
  }
}

namespace
{
  template <typename T> std::function<GenericContainer( GC_type, Desc const & )> vec_expectation()
  {
    return []( GC_type, Desc const & d ) {
      GenericContainer g;
      if constexpr ( std::is_same_v<T, int_type> ) g.set_vec_int( as_vec<T>( d ) );
      if constexpr ( std::is_same_v<T, long_type> ) g.set_vec_long( as_vec<T>( d ) );
      if constexpr ( std::is_same_v<T, real_type> ) g.set_vec_real( as_vec<T>( d ) );
      if constexpr ( std::is_same_v<T, Cx> ) g.set_vec_complex( as_vec<T>( d ) );
      return g;
    };
  }

  template <typename T> std::function<GenericContainer( GC_type, Desc const & )> mat_expectation()
  {
    return []( GC_type, Desc const & d ) {
      GenericContainer g;
      if constexpr ( std::is_same_v<T, int_type> ) g.set_mat_int( as_mat<T>( d ) );
      if constexpr ( std::is_same_v<T, long_type> ) g.set_mat_long( as_mat<T>( d ) );
      if constexpr ( std::is_same_v<T, real_type> ) g.set_mat_real( as_mat<T>( d ) );
      if constexpr ( std::is_same_v<T, Cx> ) g.set_mat_complex( as_mat<T>( d ) );
      return g;
    };
  }
}  // namespace

TEST_CASE( "promote_to_vec_int / long / real / complex from every source type", "[coverage][promote]" )
{
  SECTION( "promote_to_vec_int" )
  {
    run_promote(
      "promote_to_vec_int", &GenericContainer::promote_to_vec_int,
      { GC_type::NOTYPE, GC_type::BOOL, GC_type::INTEGER, GC_type::VEC_BOOL, GC_type::VEC_INTEGER },
      vec_expectation<int_type>() );
  }
  SECTION( "promote_to_vec_long" )
  {
    run_promote(
      "promote_to_vec_long", &GenericContainer::promote_to_vec_long,
      { GC_type::NOTYPE, GC_type::BOOL, GC_type::INTEGER, GC_type::LONG, GC_type::VEC_BOOL, GC_type::VEC_INTEGER, GC_type::VEC_LONG },
      vec_expectation<long_type>() );
  }
  SECTION( "promote_to_vec_real" )
  {
    run_promote(
      "promote_to_vec_real", &GenericContainer::promote_to_vec_real,
      { GC_type::NOTYPE, GC_type::BOOL, GC_type::INTEGER, GC_type::LONG, GC_type::REAL, GC_type::VEC_BOOL, GC_type::VEC_INTEGER,
        GC_type::VEC_LONG, GC_type::VEC_REAL },
      vec_expectation<real_type>() );
  }
  SECTION( "promote_to_vec_complex" )
  {
    run_promote(
      "promote_to_vec_complex", &GenericContainer::promote_to_vec_complex,
      { GC_type::NOTYPE, GC_type::BOOL, GC_type::INTEGER, GC_type::LONG, GC_type::REAL, GC_type::COMPLEX, GC_type::VEC_BOOL,
        GC_type::VEC_INTEGER, GC_type::VEC_LONG, GC_type::VEC_REAL, GC_type::VEC_COMPLEX },
      vec_expectation<Cx>() );
  }
}

TEST_CASE( "promote_to_mat_int / long / real / complex from every source type", "[coverage][promote]" )
{
  SECTION( "promote_to_mat_int" )
  {
    run_promote(
      "promote_to_mat_int", &GenericContainer::promote_to_mat_int,
      { GC_type::NOTYPE, GC_type::BOOL, GC_type::INTEGER, GC_type::VEC_BOOL, GC_type::VEC_INTEGER, GC_type::MAT_INTEGER },
      mat_expectation<int_type>() );
  }
  SECTION( "promote_to_mat_long" )
  {
    run_promote(
      "promote_to_mat_long", &GenericContainer::promote_to_mat_long,
      { GC_type::NOTYPE, GC_type::BOOL, GC_type::INTEGER, GC_type::LONG, GC_type::VEC_BOOL, GC_type::VEC_INTEGER, GC_type::VEC_LONG,
        GC_type::MAT_INTEGER, GC_type::MAT_LONG },
      mat_expectation<long_type>() );
  }
  SECTION( "promote_to_mat_real" )
  {
    run_promote(
      "promote_to_mat_real", &GenericContainer::promote_to_mat_real,
      { GC_type::NOTYPE, GC_type::BOOL, GC_type::INTEGER, GC_type::LONG, GC_type::REAL, GC_type::VEC_BOOL, GC_type::VEC_INTEGER,
        GC_type::VEC_LONG, GC_type::VEC_REAL, GC_type::MAT_INTEGER, GC_type::MAT_LONG, GC_type::MAT_REAL },
      mat_expectation<real_type>() );
  }
  SECTION( "promote_to_mat_complex" )
  {
    run_promote(
      "promote_to_mat_complex", &GenericContainer::promote_to_mat_complex,
      { GC_type::NOTYPE, GC_type::BOOL, GC_type::INTEGER, GC_type::LONG, GC_type::REAL, GC_type::COMPLEX, GC_type::VEC_BOOL,
        GC_type::VEC_INTEGER, GC_type::VEC_LONG, GC_type::VEC_REAL, GC_type::VEC_COMPLEX, GC_type::MAT_INTEGER, GC_type::MAT_LONG,
        GC_type::MAT_REAL, GC_type::MAT_COMPLEX },
      mat_expectation<Cx>() );
  }
}

TEST_CASE( "promote_to_vector from every source type", "[coverage][promote]" )
{
  run_promote(
    "promote_to_vector", &GenericContainer::promote_to_vector,
    all_types_but( { GC_type::MAT_INTEGER, GC_type::MAT_LONG, GC_type::MAT_REAL, GC_type::MAT_COMPLEX, GC_type::MAP } ),
    []( GC_type const t, Desc const & d ) {
      GenericContainer const src{ sample( t ) };
      GenericContainer       g;
      switch ( t )
      {
        case GC_type::VECTOR: return src;  // unchanged
        case GC_type::NOTYPE: g.set_vector( 1 ); return g;  // one empty element
        case GC_type::VEC_POINTER:
        case GC_type::VEC_STRING:
        case GC_type::VEC_BOOL:
        case GC_type::VEC_INTEGER:
        case GC_type::VEC_LONG:
        case GC_type::VEC_REAL:
        case GC_type::VEC_COMPLEX:
        {
          g.set_vector( src.get_num_elements() );
          for ( std::size_t i{ 0 }; i < src.get_num_elements(); ++i )
          {
            switch ( t )
            {
              case GC_type::VEC_POINTER: g[i].set_pointer( src.get_vec_pointer()[i] ); break;
              case GC_type::VEC_STRING: g[i].set_string( src.get_vec_string()[i] ); break;
              case GC_type::VEC_BOOL: g[i].set_bool( conv<bool>( d.v[i] ) ); break;
              case GC_type::VEC_INTEGER: g[i].set_int( conv<int_type>( d.v[i] ) ); break;
              case GC_type::VEC_LONG: g[i].set_long( conv<long_type>( d.v[i] ) ); break;
              case GC_type::VEC_REAL: g[i].set_real( conv<real_type>( d.v[i] ) ); break;
              default: g[i].set_complex( d.v[i] ); break;
            }
          }
          return g;
        }
        default: break;  // scalars: a vector with the scalar as its only element
      }
      g.set_vector( 1 );
      g[0] = src;
      return g;
    } );

  SECTION( "the element keeps its own type" )
  {
    GenericContainer g;
    g.set_bool( true );
    g.promote_to_vector();
    REQUIRE( g.get_type() == GC_type::VECTOR );
    CHECK( std::as_const( g )( 0 ).get_type() == GC_type::BOOL );
    GenericContainer s;
    s.set_string( "abc" );
    s.promote_to_vector();
    CHECK( std::as_const( s )( 0 ).get_string() == "abc" );
  }
}

// =============================================================================
// copyto_*: every target from every source type
// =============================================================================

TEST_CASE( "copyto_vec_* from every source type", "[coverage][copyto]" )
{
  // a numeric source is always allowed; an empty container gives an empty vector
  auto const numeric = all_types_but( { GC_type::POINTER, GC_type::STRING, GC_type::VEC_POINTER, GC_type::VEC_STRING, GC_type::MAP } );

  SECTION( "int" )
  {
    run_copyto<vec_int_type>(
      "copyto_vec_int", []( GenericContainer const & g, vec_int_type & o, char const * w ) { g.copyto_vec_int( o, w ); }, numeric,
      []( GC_type t, Desc const & d ) { return t == GC_type::NOTYPE ? vec_int_type{} : as_vec<int_type>( d ); } );
  }
  SECTION( "uint" )
  {
    run_copyto<vec_uint_type>(
      "copyto_vec_uint", []( GenericContainer const & g, vec_uint_type & o, char const * w ) { g.copyto_vec_uint( o, w ); }, numeric,
      []( GC_type t, Desc const & d ) { return t == GC_type::NOTYPE ? vec_uint_type{} : as_vec<uint_type>( d ); } );
  }
  SECTION( "long" )
  {
    run_copyto<vec_long_type>(
      "copyto_vec_long", []( GenericContainer const & g, vec_long_type & o, char const * w ) { g.copyto_vec_long( o, w ); }, numeric,
      []( GC_type t, Desc const & d ) { return t == GC_type::NOTYPE ? vec_long_type{} : as_vec<long_type>( d ); } );
  }
  SECTION( "ulong" )
  {
    run_copyto<vec_ulong_type>(
      "copyto_vec_ulong", []( GenericContainer const & g, vec_ulong_type & o, char const * w ) { g.copyto_vec_ulong( o, w ); }, numeric,
      []( GC_type t, Desc const & d ) { return t == GC_type::NOTYPE ? vec_ulong_type{} : as_vec<ulong_type>( d ); } );
  }
  SECTION( "real" )
  {
    run_copyto<vec_real_type>(
      "copyto_vec_real", []( GenericContainer const & g, vec_real_type & o, char const * w ) { g.copyto_vec_real( o, w ); }, numeric,
      []( GC_type t, Desc const & d ) { return t == GC_type::NOTYPE ? vec_real_type{} : as_vec<real_type>( d ); } );
  }
  SECTION( "complex" )
  {
    run_copyto<vec_complex_type>(
      "copyto_vec_complex", []( GenericContainer const & g, vec_complex_type & o, char const * w ) { g.copyto_vec_complex( o, w ); },
      numeric, []( GC_type t, Desc const & d ) { return t == GC_type::NOTYPE ? vec_complex_type{} : as_vec<Cx>( d ); } );
  }
}

TEST_CASE( "copyto_vec_string", "[coverage][copyto]" )
{
  vec_string_type out{ "stale" };

  GenericContainer s;
  s.set_string( "one" );
  s.copyto_vec_string( out, "ctx" );
  CHECK( out == vec_string_type{ "one" } );

  GenericContainer vs;
  vs.set_vec_string( vec_string_type{ "a", "b", "c" } );
  vs.copyto_vec_string( out, "ctx" );
  CHECK( out == vec_string_type{ "a", "b", "c" } );
  vs.copyto_vec_string( vs.get_vec_string(), "ctx" );  // output aliasing the input
  CHECK( std::as_const( vs ).get_vec_string() == vec_string_type{ "a", "b", "c" } );

  GenericContainer v;
  v.set_vector( 2 );
  v[0].set_string( "x" );
  v[1].set_string( "y" );
  v.copyto_vec_string( out, "ctx" );
  CHECK( out == vec_string_type{ "x", "y" } );

  out = { "keep" };
  v[1].set_int( 4 );
  CHECK_THROWS_AS( v.copyto_vec_string( out, "ctx" ), std::runtime_error );
  CHECK( out == vec_string_type{ "keep" } );

  for ( int i{ 0 }; i < num_gc_types; ++i )
  {
    GC_type const t{ type_at( i ) };
    if ( t == GC_type::STRING || t == GC_type::VEC_STRING || t == GC_type::VECTOR ) continue;
    CAPTURE( std::string( to_string( t ) ) );
    CHECK_THROWS_AS( sample( t ).copyto_vec_string( out, "ctx" ), std::runtime_error );
    CHECK( out == vec_string_type{ "keep" } );
  }
  CHECK( message_of( [&] { GenericContainer().copyto_vec_string( out, "where_marker" ); } ).find( "where_marker" ) != std::string::npos );
}

TEST_CASE( "copyto_mat_* from every source type", "[coverage][copyto]" )
{
  using S = std::set<GC_type>;
  S const mat_int_src{ GC_type::NOTYPE, GC_type::BOOL, GC_type::INTEGER, GC_type::VEC_BOOL, GC_type::VEC_INTEGER, GC_type::MAT_INTEGER, GC_type::VECTOR };
  S       mat_long_src{ mat_int_src };
  mat_long_src.insert( { GC_type::LONG, GC_type::VEC_LONG, GC_type::MAT_LONG } );
  S mat_real_src{ mat_long_src };
  mat_real_src.insert( { GC_type::REAL, GC_type::VEC_REAL, GC_type::MAT_REAL } );
  S mat_complex_src{ mat_real_src };
  mat_complex_src.insert( { GC_type::COMPLEX, GC_type::VEC_COMPLEX, GC_type::MAT_COMPLEX } );

  SECTION( "int" )
  {
    run_copyto<mat_int_type>(
      "copyto_mat_int", []( GenericContainer const & g, mat_int_type & o, char const * w ) { g.copyto_mat_int( o, w ); }, mat_int_src,
      []( GC_type, Desc const & d ) { return as_mat<int_type>( d ); } );
  }
  SECTION( "long" )
  {
    run_copyto<mat_long_type>(
      "copyto_mat_long", []( GenericContainer const & g, mat_long_type & o, char const * w ) { g.copyto_mat_long( o, w ); }, mat_long_src,
      []( GC_type, Desc const & d ) { return as_mat<long_type>( d ); } );
  }
  SECTION( "real" )
  {
    run_copyto<mat_real_type>(
      "copyto_mat_real", []( GenericContainer const & g, mat_real_type & o, char const * w ) { g.copyto_mat_real( o, w ); }, mat_real_src,
      []( GC_type, Desc const & d ) { return as_mat<real_type>( d ); } );
  }
  SECTION( "complex" )
  {
    run_copyto<mat_complex_type>(
      "copyto_mat_complex", []( GenericContainer const & g, mat_complex_type & o, char const * w ) { g.copyto_mat_complex( o, w ); },
      mat_complex_src, []( GC_type, Desc const & d ) { return as_mat<Cx>( d ); } );
  }
}

namespace
{
  //! containers that hold the value `z` as a scalar, as a vector element and as a matrix element,
  //! all of the same kind
  std::vector<GenericContainer> poisoned( GC_type const kind, Cx const & z )
  {
    std::vector<GenericContainer> res;
    GenericContainer              s;
    GenericContainer              v;
    GenericContainer              m;
    switch ( kind )
    {
      case GC_type::INTEGER:
        s.set_int( conv<int_type>( z ) );
        v.set_vec_int( vec_int_type{ 0, conv<int_type>( z ) } );
        m.set_mat_int( 1, 2 );
        m.get_mat_int()( 0, 1 ) = conv<int_type>( z );
        break;
      case GC_type::LONG:
        s.set_long( conv<long_type>( z ) );
        v.set_vec_long( vec_long_type{ 0, conv<long_type>( z ) } );
        m.set_mat_long( 1, 2 );
        m.get_mat_long()( 0, 1 ) = conv<long_type>( z );
        break;
      case GC_type::REAL:
        s.set_real( z.real() );
        v.set_vec_real( vec_real_type{ 0, z.real() } );
        m.set_mat_real( 1, 2 );
        m.get_mat_real()( 0, 1 ) = z.real();
        break;
      default:
        s.set_complex( z );
        v.set_vec_complex( vec_complex_type{ Cx( 0 ), z } );
        m.set_mat_complex( 1, 2 );
        m.get_mat_complex()( 0, 1 ) = z;
        break;
    }
    res.push_back( s );
    res.push_back( v );
    res.push_back( m );
    return res;
  }

  enum Target : unsigned { T_INT = 1, T_UINT = 2, T_LONG = 4, T_ULONG = 8, T_REAL = 16 };

  struct Poison
  {
    GC_type  kind;
    Cx       z;
    unsigned rejected_by;
  };
}  // namespace

TEST_CASE( "copyto_vec_* reject values that cannot be represented", "[coverage][copyto][errors]" )
{
  constexpr unsigned ints{ T_INT | T_UINT | T_LONG | T_ULONG };
  constexpr unsigned uns{ T_UINT | T_ULONG };
  std::vector<Poison> const table{
    { GC_type::LONG, Cx( 5e9, 0 ), T_INT | T_UINT },  // > INT_MAX and > UINT_MAX
    { GC_type::LONG, Cx( 3e9, 0 ), T_INT },           // > INT_MAX, fits unsigned
    { GC_type::LONG, Cx( -1, 0 ), uns },
    { GC_type::INTEGER, Cx( -1, 0 ), uns },
    { GC_type::REAL, Cx( 2.5, 0 ), ints },
    { GC_type::REAL, Cx( -1, 0 ), uns },
    { GC_type::REAL, Cx( 1e30, 0 ), ints },
    { GC_type::REAL, Cx( 3e9, 0 ), T_INT },
    { GC_type::REAL, Cx( std::numeric_limits<double>::quiet_NaN(), 0 ), ints },
    { GC_type::REAL, Cx( std::numeric_limits<double>::infinity(), 0 ), ints },
    { GC_type::COMPLEX, Cx( 1, 1 ), ints | T_REAL },
    { GC_type::COMPLEX, Cx( 2.5, 0 ), ints },
    { GC_type::COMPLEX, Cx( -1, 0 ), uns },
    { GC_type::COMPLEX, Cx( 1e30, 0 ), ints },
    { GC_type::COMPLEX, Cx( 4, 0 ), 0 },
  };

  for ( Poison const & p : table )
  {
    for ( GenericContainer const & g : poisoned( p.kind, p.z ) )
    {
      CAPTURE( std::string( to_string( g.get_type() ) ), p.z.real(), p.z.imag() );
      vec_int_type   vi{ 99 };
      vec_uint_type  vu{ 99 };
      vec_long_type  vl{ 99 };
      vec_ulong_type vul{ 99 };
      vec_real_type  vr{ 99 };
      auto const     check = [&]( unsigned bit, auto const & fn, auto & out ) {
        auto const keep{ out };
        if ( ( p.rejected_by & bit ) != 0 )
        {
          CHECK_THROWS_AS( fn( g, out ), std::runtime_error );
          CHECK( out == keep );
        }
        else
        {
          CHECK_NOTHROW( fn( g, out ) );
        }
      };
      check( T_INT, []( GenericContainer const & x, vec_int_type & o ) { x.copyto_vec_int( o, "ctx" ); }, vi );
      check( T_UINT, []( GenericContainer const & x, vec_uint_type & o ) { x.copyto_vec_uint( o, "ctx" ); }, vu );
      check( T_LONG, []( GenericContainer const & x, vec_long_type & o ) { x.copyto_vec_long( o, "ctx" ); }, vl );
      check( T_ULONG, []( GenericContainer const & x, vec_ulong_type & o ) { x.copyto_vec_ulong( o, "ctx" ); }, vul );
      check( T_REAL, []( GenericContainer const & x, vec_real_type & o ) { x.copyto_vec_real( o, "ctx" ); }, vr );
    }
  }

  SECTION( "values at the edge of the target range" )
  {
    GenericContainer g;
    vec_int_type     vi;
    g.set_long( std::numeric_limits<int_type>::max() );
    g.copyto_vec_int( vi, "ctx" );
    CHECK( vi == vec_int_type{ std::numeric_limits<int_type>::max() } );
    g.set_long( std::numeric_limits<int_type>::min() );
    g.copyto_vec_int( vi, "ctx" );
    CHECK( vi == vec_int_type{ std::numeric_limits<int_type>::min() } );
    g.set_long( static_cast<long_type>( std::numeric_limits<int_type>::max() ) + 1 );
    CHECK_THROWS_AS( g.copyto_vec_int( vi, "ctx" ), std::runtime_error );
    g.set_long( static_cast<long_type>( std::numeric_limits<int_type>::min() ) - 1 );
    CHECK_THROWS_AS( g.copyto_vec_int( vi, "ctx" ), std::runtime_error );

    vec_uint_type vu;
    g.set_long( static_cast<long_type>( std::numeric_limits<uint_type>::max() ) );
    g.copyto_vec_uint( vu, "ctx" );
    CHECK( vu == vec_uint_type{ std::numeric_limits<uint_type>::max() } );
    g.set_real( 4294967296.0 );  // 2^32
    CHECK_THROWS_AS( g.copyto_vec_uint( vu, "ctx" ), std::runtime_error );
    g.set_real( 4294967295.0 );
    CHECK_NOTHROW( g.copyto_vec_uint( vu, "ctx" ) );

    vec_long_type vl;
    g.set_real( 9223372036854775808.0 );  // 2^63
    CHECK_THROWS_AS( g.copyto_vec_long( vl, "ctx" ), std::runtime_error );
    g.set_real( -9223372036854775808.0 );  // -2^63
    g.copyto_vec_long( vl, "ctx" );
    CHECK( vl == vec_long_type{ std::numeric_limits<long_type>::min() } );
  }

  SECTION( "the context appears in the message" )
  {
    GenericContainer g;
    g.set_real( 0.5 );
    vec_int_type out;
    CHECK( message_of( [&] { g.copyto_vec_int( out, "where_marker" ); } ).find( "where_marker" ) != std::string::npos );
  }

  SECTION( "a generic vector converts element by element and reports the bad one" )
  {
    GenericContainer v;
    v.set_vector( 3 );
    v[0].set_int( 1 );
    v[1].set_real( 2.0 );
    v[2].set_long( 3 );
    vec_int_type     vi;
    vec_uint_type    vu;
    vec_long_type    vl;
    vec_ulong_type   vul;
    vec_real_type    vr;
    vec_complex_type vc;
    v.copyto_vec_int( vi, "ctx" );
    v.copyto_vec_uint( vu, "ctx" );
    v.copyto_vec_long( vl, "ctx" );
    v.copyto_vec_ulong( vul, "ctx" );
    v.copyto_vec_real( vr, "ctx" );
    v.copyto_vec_complex( vc, "ctx" );
    CHECK( vi == vec_int_type{ 1, 2, 3 } );
    CHECK( vu == vec_uint_type{ 1, 2, 3 } );
    CHECK( vl == vec_long_type{ 1, 2, 3 } );
    CHECK( vul == vec_ulong_type{ 1, 2, 3 } );
    CHECK( vr == vec_real_type{ 1, 2, 3 } );
    CHECK( vc == vec_complex_type{ Cx( 1 ), Cx( 2 ), Cx( 3 ) } );
    v[1].set_string( "bad" );
    CHECK_THROWS_AS( v.copyto_vec_int( vi, "ctx" ), std::runtime_error );
    CHECK_THROWS_AS( v.copyto_vec_uint( vu, "ctx" ), std::runtime_error );
    CHECK_THROWS_AS( v.copyto_vec_long( vl, "ctx" ), std::runtime_error );
    CHECK_THROWS_AS( v.copyto_vec_ulong( vul, "ctx" ), std::runtime_error );
    CHECK_THROWS_AS( v.copyto_vec_real( vr, "ctx" ), std::runtime_error );
    CHECK_THROWS_AS( v.copyto_vec_complex( vc, "ctx" ), std::runtime_error );
    CHECK( vi == vec_int_type{ 1, 2, 3 } );
  }
}

TEST_CASE( "copyto_mat_* from a generic vector of columns", "[coverage][copyto][errors]" )
{
  GenericContainer cols;
  cols.set_vector( 2 );
  cols[0].set_vec_int( vec_int_type{ 1, 2, 3 } );
  cols[1].set_vec_int( vec_int_type{ 4, 5, 6 } );

  mat_int_type     mi;
  mat_long_type    ml;
  mat_real_type    mr;
  mat_complex_type mc;
  cols.copyto_mat_int( mi, "ctx" );
  cols.copyto_mat_long( ml, "ctx" );
  cols.copyto_mat_real( mr, "ctx" );
  cols.copyto_mat_complex( mc, "ctx" );
  for ( std::size_t i{ 0 }; i < 3; ++i )
    for ( std::size_t j{ 0 }; j < 2; ++j )
    {
      int const k{ static_cast<int>( 1 + i + 3 * j ) };
      CHECK( mi( i, j ) == k );
      CHECK( ml( i, j ) == k );
      CHECK( mr( i, j ) == k );
      CHECK( mc( i, j ) == Cx( k ) );
    }
  CHECK( mi.num_rows() == 3 );
  CHECK( mi.num_cols() == 2 );

  SECTION( "columns of different length" )
  {
    cols[1].set_vec_int( vec_int_type{ 4, 5 } );
    mat_int_type const keep_i( 1, 2 );
    mi = keep_i;
    CHECK_THROWS_AS( cols.copyto_mat_int( mi, "ctx" ), std::runtime_error );
    CHECK_THROWS_AS( cols.copyto_mat_long( ml, "ctx" ), std::runtime_error );
    CHECK_THROWS_AS( cols.copyto_mat_real( mr, "ctx" ), std::runtime_error );
    CHECK_THROWS_AS( cols.copyto_mat_complex( mc, "ctx" ), std::runtime_error );
    CHECK( mi == keep_i );
  }
  SECTION( "an empty generic vector is not a matrix" )
  {
    GenericContainer empty_vec;
    empty_vec.set_vector( 0 );
    CHECK_THROWS_AS( empty_vec.copyto_mat_int( mi, "ctx" ), std::runtime_error );
    CHECK_THROWS_AS( empty_vec.copyto_mat_long( ml, "ctx" ), std::runtime_error );
    CHECK_THROWS_AS( empty_vec.copyto_mat_real( mr, "ctx" ), std::runtime_error );
    CHECK_THROWS_AS( empty_vec.copyto_mat_complex( mc, "ctx" ), std::runtime_error );
  }
  SECTION( "a column that cannot be converted" )
  {
    cols[0].set_vec_real( vec_real_type{ 1.5, 2.5, 3.5 } );
    cols[1].set_vec_real( vec_real_type{ 1.0, 2.0, 3.0 } );
    CHECK_THROWS_AS( cols.copyto_mat_int( mi, "ctx" ), std::runtime_error );
    CHECK_THROWS_AS( cols.copyto_mat_long( ml, "ctx" ), std::runtime_error );
    CHECK_NOTHROW( cols.copyto_mat_real( mr, "ctx" ) );
    CHECK( mr( 2, 0 ) == 3.5 );
    cols[0].set_vec_complex( vec_complex_type{ Cx( 1, 1 ), Cx( 2, 0 ), Cx( 3, 0 ) } );
    CHECK_THROWS_AS( cols.copyto_mat_real( mr, "ctx" ), std::runtime_error );
    CHECK_NOTHROW( cols.copyto_mat_complex( mc, "ctx" ) );
    CHECK( mc( 0, 0 ) == Cx( 1, 1 ) );
    cols[0].set_vec_string( vec_string_type{ "a", "b", "c" } );
    CHECK_THROWS_AS( cols.copyto_mat_complex( mc, "ctx" ), std::runtime_error );
  }
  SECTION( "the output may alias the input" )
  {
    GenericContainer m;
    m.set_mat_real( as_mat<real_type>( desc_of( GC_type::MAT_REAL, false ) ) );
    mat_real_type const before{ std::as_const( m ).get_mat_real() };
    m.copyto_mat_real( m.get_mat_real(), "ctx" );
    CHECK( std::as_const( m ).get_mat_real() == before );
  }
}

// =============================================================================
// remaining error paths
// =============================================================================

TEST_CASE( "free_pointer and erase reject the wrong stored type", "[coverage][errors]" )
{
  GenericContainer g;
  g.set_int( 3 );
  CHECK_THROWS_AS( g.free_pointer(), std::runtime_error );
  CHECK( g.get_type() == GC_type::INTEGER );
  CHECK_THROWS_AS( g.erase( "k" ), std::runtime_error );
  CHECK( g.get_int() == 3 );

  g.set_pointer( &g_dummy_a );
  g.free_pointer();
  CHECK( g.empty() );
  g.free_pointer();  // an empty container is accepted
  CHECK( g.empty() );
}

TEST_CASE( "get_value<T> range checks of the generic integer overload", "[coverage][get_value][errors]" )
{
  GenericContainer g;
  g.set_int( 70000 );
  unsigned short us{ 5 };
  short          s{ 5 };
  CHECK_THROWS_AS( g.get_value( us, "ctx" ), std::runtime_error );
  CHECK_THROWS_AS( g.get_value( s, "ctx" ), std::runtime_error );
  CHECK( us == 5 );
  CHECK( s == 5 );
  g.set_int( 300 );
  g.get_value( us, "ctx" );
  g.get_value( s, "ctx" );
  CHECK( us == 300 );
  CHECK( s == 300 );
  g.set_int( -1 );
  CHECK_THROWS_AS( g.get_value( us, "ctx" ), std::runtime_error );  // negative into unsigned
  g.get_value( s, "ctx" );
  CHECK( s == -1 );
  g.set_long( -40000 );
  CHECK_THROWS_AS( g.get_value( s, "ctx" ), std::runtime_error );

  unsigned long ul{ 0 };
  long          sl{ 0 };
  g.set_long( 5'000'000'000LL );
  g.get_value( ul, "ctx" );
  g.get_value( sl, "ctx" );
  CHECK( ul == 5'000'000'000UL );
  CHECK( sl == 5'000'000'000L );
  unsigned char uc{ 1 };
  CHECK_THROWS_AS( g.get_value( uc, "ctx" ), std::runtime_error );
  CHECK( uc == 1 );
}

TEST_CASE( "read_formatted_data rejects ragged rows and bad numbers", "[coverage][errors]" )
{
  GenericContainer ok;
  std::istringstream good( "# comment\na b\n1 2\n3 4\n" );
  ok.read_formatted_data( good );
  REQUIRE( ok.exists( "data" ) );
  CHECK( ok( "data" )( 0 ).get_vec_real() == vec_real_type{ 1, 3 } );
  CHECK( ok( "data" )( 1 ).get_vec_real() == vec_real_type{ 2, 4 } );

  GenericContainer   ragged;
  std::istringstream rows( "a b\n1 2\n3\n" );
  CHECK_THROWS_AS( ragged.read_formatted_data( rows ), std::runtime_error );
  GenericContainer   bad;
  std::istringstream num( "a b\n1 2\n3 x4\n" );
  CHECK_THROWS_AS( bad.read_formatted_data( num ), std::runtime_error );
}

TEST_CASE( "de_serialize and serialize reject inconsistent data", "[coverage][serialize][errors]" )
{
  GenericContainer s;
  s.set_string( "ab" );
  std::vector<uint8_t> buf;
  s.serialize( buf );
  REQUIRE( buf.size() > 8 );
  GenericContainer ok;
  CHECK_NOTHROW( ok.de_serialize( buf ) );
  CHECK( gc_equal( ok, s ) );
  for ( std::size_t k{ 4 }; k < 8; ++k ) buf[k] = 0;  // length prefix of the string = 0
  GenericContainer bad;
  CHECK_THROWS_AS( bad.de_serialize( buf ), std::runtime_error );
  CHECK( message_of( [&] { GenericContainer b2; b2.de_serialize( buf ); } ).find( "string" ) != std::string::npos );

  GenericContainer m;
  m.set_mat_real( 2, 2 );
  m.get_mat_real().pop_back();  // 2 x 2 matrix with three stored elements
  std::vector<uint8_t> out;
  CHECK_THROWS_AS( m.serialize( out ), std::runtime_error );
}
