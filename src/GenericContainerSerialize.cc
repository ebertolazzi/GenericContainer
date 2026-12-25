/*--------------------------------------------------------------------------*\
 |                                                                          |
 |  Copyright (C) 2021                                                      |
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
// file: GenericContainerSerialize.cc
//

#ifdef _MSC_VER
#pragma warning( disable : 4661 )
#endif

#include "GenericContainer/GenericContainer.hh"

#include <limits>
#include "GenericContainer/GenericContainerLibs.hh"
#include <cstring>
#include <cstdint>

namespace GC_namespace
{

  using std::memcpy;

  static constexpr char serialize_msg[]{
    "GenericContainer::serialize, memory exausted use method mem_size() to estimate memory requirement"
  };

  static constexpr char deserialize_msg[]{
    "GenericContainer::de_serialize, buffer exhausted or corrupted input"
  };

  static int32_t int8_to_buffer( int8_t in, uint8_t * buffer, int32_t const available )
  {
    GC_assert( available >= 1, serialize_msg );
    buffer[0] = static_cast<uint8_t>( in );
    return sizeof( int8_t );
  }

  static int32_t uint32_to_buffer( uint32_t in, uint8_t * buffer, int32_t const available )
  {
    GC_assert( available >= 4, serialize_msg );
    buffer[0] = static_cast<uint8_t>( in & 0xFF );
    in >>= 8;
    buffer[1] = static_cast<uint8_t>( in & 0xFF );
    in >>= 8;
    buffer[2] = static_cast<uint8_t>( in & 0xFF );
    in >>= 8;
    buffer[3] = static_cast<uint8_t>( in & 0xFF );
    return sizeof( uint32_t );
  }

  static int32_t int32_to_buffer( int32_t in, uint8_t * buffer, int32_t const available )
  {
    uint32_t tmp;
    memcpy( &tmp, &in, sizeof( tmp ) );
    return uint32_to_buffer( tmp, buffer, available );
  }

  static int32_t uint64_to_buffer( uint64_t in, uint8_t * buffer, int32_t const available )
  {
    GC_assert( available >= 8, serialize_msg );
    buffer[0] = static_cast<uint8_t>( in & 0xFF );
    in >>= 8;
    buffer[1] = static_cast<uint8_t>( in & 0xFF );
    in >>= 8;
    buffer[2] = static_cast<uint8_t>( in & 0xFF );
    in >>= 8;
    buffer[3] = static_cast<uint8_t>( in & 0xFF );
    in >>= 8;
    buffer[4] = static_cast<uint8_t>( in & 0xFF );
    in >>= 8;
    buffer[5] = static_cast<uint8_t>( in & 0xFF );
    in >>= 8;
    buffer[6] = static_cast<uint8_t>( in & 0xFF );
    in >>= 8;
    buffer[7] = static_cast<uint8_t>( in & 0xFF );
    return sizeof( int64_t );
  }

  static int32_t int64_to_buffer( int64_t in, uint8_t * buffer, int32_t const available )
  {
    uint64_t tmp;
    memcpy( &tmp, &in, sizeof( tmp ) );
    return uint64_to_buffer( tmp, buffer, available );
  }

  static int32_t double_to_buffer( double const in, uint8_t * buffer, int32_t const available )
  {
    uint64_t tmp;
    memcpy( &tmp, &in, sizeof( tmp ) );
    uint64_to_buffer( tmp, buffer, available );
    return sizeof( double );
  }

  //!
  //! Narrow a length/dimension to the int32 used by the wire format.
  //! Throws std::runtime_error (never silently truncates).
  //!
  static int32_t to_i32( uint64_t const v, char const * const what )
  {
    GC_assert(
      v <= static_cast<uint64_t>( std::numeric_limits<int32_t>::max() ),
      "GenericContainer::serialize, {} {} exceeds the int32 wire-format limit",
      what, v
    );
    return static_cast<int32_t>( v );
  }

  //!
  //! Number of elements `nr*nc` of a matrix as written on the wire.  Checks that
  //! both dimensions fit int32 (so the product cannot overflow 64 bits) and that
  //! the storage really holds `nr*nc` elements: the wire format stores the
  //! dimensions only, de_serialize reads exactly `nr*nc` elements.
  //!
  template <typename MAT> static uint64_t mat_count( MAT const & m )
  {
    uint64_t const nr{ m.num_rows() };
    uint64_t const nc{ m.num_cols() };
    to_i32( nr, "matrix dimension" );
    to_i32( nc, "matrix dimension" );
    GC_assert(
      m.size() == nr * nc,
      "GenericContainer::serialize, inconsistent matrix: {} x {} but {} stored elements",
      nr, nc, m.size()
    );
    return nr * nc;
  }

  //!
  //! Pointers travel as int64 (sign-extended intptr_t).  On targets with
  //! narrower pointers the value read back must fit, otherwise it is rejected
  //! instead of being truncated.
  //!
  //! WARNING: a POINTER / VEC_POINTER read from untrusted data is an arbitrary
  //! address.  The value is stored as is (it is only meaningful when the buffer
  //! was produced by the same process); never dereference it unless the
  //! buffer is trusted.
  //!
  static pointer_type ptr_from_wire( int64_t const v )
  {
    if constexpr ( sizeof( intptr_t ) < sizeof( int64_t ) )
    {
      GC_assert(
        v >= static_cast<int64_t>( std::numeric_limits<intptr_t>::min() ) &&
          v <= static_cast<int64_t>( std::numeric_limits<intptr_t>::max() ),
        "GenericContainer::de_serialize, pointer value {} does not fit this platform", v
      );
    }
    return reinterpret_cast<pointer_type>( static_cast<intptr_t>( v ) );
  }

  /* ---------------------------------------------------------------------------- */

  static int32_t buffer_to_uint8( uint8_t const * buffer, int32_t const available, uint8_t * out )
  {
    GC_assert( available >= 1, deserialize_msg );
    *out = buffer[0];
    return sizeof( uint8_t );
  }

  static int32_t buffer_to_uint32( uint8_t const * buffer, int32_t const available, uint32_t * out )
  {
    GC_assert( available >= 4, deserialize_msg );
    uint32_t const tmp0{ buffer[0] };
    uint32_t const tmp1{ buffer[1] };
    uint32_t const tmp2{ buffer[2] };
    uint32_t const tmp3{ buffer[3] };
    *out = tmp0 | ( tmp1 << 8 ) | ( tmp2 << 16 ) | ( tmp3 << 24 );
    return sizeof( int32_t );
  }

  static int32_t buffer_to_int32( uint8_t const * buffer, int32_t const available, int32_t * out )
  {
    uint32_t tmp;
    int32_t  nb{ buffer_to_uint32( buffer, available, &tmp ) };
    memcpy( out, &tmp, sizeof( tmp ) );
    return nb;
  }

  static int32_t buffer_to_uint64( uint8_t const * buffer, int32_t const available, uint64_t * out )
  {
    GC_assert( available >= 8, deserialize_msg );
    uint64_t const tmp0{ buffer[0] };
    uint64_t const tmp1{ buffer[1] };
    uint64_t const tmp2{ buffer[2] };
    uint64_t const tmp3{ buffer[3] };
    uint64_t const tmp4{ buffer[4] };
    uint64_t const tmp5{ buffer[5] };
    uint64_t const tmp6{ buffer[6] };
    uint64_t const tmp7{ buffer[7] };
    *out = tmp0 | ( tmp1 << 8 ) | ( tmp2 << 16 ) | ( tmp3 << 24 ) | ( tmp4 << 32 ) | ( tmp5 << 40 ) | ( tmp6 << 48 ) |
           ( tmp7 << 56 );
    return sizeof( uint64_t );
  }

  static int32_t buffer_to_int64( uint8_t const * buffer, int32_t const available, int64_t * out )
  {
    uint64_t tmp;
    int32_t  nb{ buffer_to_uint64( buffer, available, &tmp ) };
    memcpy( out, &tmp, sizeof( tmp ) );
    return nb;
  }

  static int32_t buffer_to_double( uint8_t const * buffer, int32_t const available, double * out )
  {
    uint64_t tmp;
    int32_t  nb{ buffer_to_uint64( buffer, available, &tmp ) };
    memcpy( out, &tmp, sizeof( tmp ) );
    return nb;
  }

  //!
  //! Serialized size computed in 64 bits through the public accessors, so a
  //! container larger than the int32 wire-format limit is detected instead
  //! of silently truncated.
  //!
  static uint64_t gc_mem_size( GenericContainer const & gc )
  {
    constexpr uint64_t header_size{ sizeof( int32_t ) };
    constexpr uint64_t len_size{ sizeof( int32_t ) };
    constexpr uint64_t ptr_size{ 8 };
    uint64_t           res{ 0 };
    switch ( gc.get_type() )
    {
      case GC_type::NOTYPE: res = header_size; break;
      case GC_type::BOOL: res = header_size + 1; break;
      case GC_type::INTEGER: res = header_size + sizeof( int_type ); break;
      case GC_type::LONG: res = header_size + sizeof( long_type ); break;
      case GC_type::REAL: res = header_size + sizeof( real_type ); break;
      case GC_type::POINTER: res = header_size + ptr_size; break;
      case GC_type::STRING: res = header_size + gc.get_string().length() + 5; break;
      case GC_type::COMPLEX: res = header_size + sizeof( complex_type ); break;
      case GC_type::VEC_POINTER: res = header_size + len_size + ptr_size * gc.get_vec_pointer().size(); break;
      case GC_type::VEC_BOOL: res = header_size + len_size + gc.get_vec_bool().size(); break;
      case GC_type::VEC_INTEGER: res = header_size + len_size + sizeof( int_type ) * gc.get_vec_int().size(); break;
      case GC_type::VEC_LONG: res = header_size + len_size + sizeof( long_type ) * gc.get_vec_long().size(); break;
      case GC_type::VEC_REAL: res = header_size + len_size + sizeof( real_type ) * gc.get_vec_real().size(); break;
      case GC_type::VEC_COMPLEX:
        res = header_size + len_size + sizeof( complex_type ) * gc.get_vec_complex().size();
        break;
      case GC_type::MAT_INTEGER:
        res = header_size + 2 * len_size + sizeof( int_type ) * mat_count( gc.get_mat_int() );
        break;
      case GC_type::MAT_LONG:
        res = header_size + 2 * len_size + sizeof( long_type ) * mat_count( gc.get_mat_long() );
        break;
      case GC_type::MAT_REAL:
        res = header_size + 2 * len_size + sizeof( real_type ) * mat_count( gc.get_mat_real() );
        break;
      case GC_type::MAT_COMPLEX:
        res = header_size + 2 * len_size + sizeof( complex_type ) * mat_count( gc.get_mat_complex() );
        break;
      case GC_type::VEC_STRING:
        res = header_size + len_size;
        for ( auto & s : gc.get_vec_string() ) res += len_size + s.length() + 1;
        break;
      case GC_type::VECTOR:
        res = header_size + len_size;
        for ( auto & S : gc.get_vector() ) res += gc_mem_size( S );
        break;
      case GC_type::MAP:
        res = header_size + len_size;
        for ( auto & [fst, snd] : gc.get_map() ) res += len_size + fst.length() + 1 + gc_mem_size( snd );
        break;
    }
    return res;
  }

  int32_t GenericContainer::mem_size() const
  {
    uint64_t const res{ gc_mem_size( *this ) };
    GC_assert(
      res <= uint64_t( std::numeric_limits<int32_t>::max() ),
      "GenericContainer::mem_size() serialized size {} exceeds the int32 wire-format limit",
      res
    );
    return static_cast<int32_t>( res );
  }

  int32_t GenericContainer::serialize( std::vector<uint8_t> & buffer ) const
  {
    int32_t const sz{ static_cast<int32_t>( mem_size() ) };
    buffer.resize( static_cast<std::size_t>( sz ) );
    return this->serialize( sz, buffer.data() );
  }

  int32_t GenericContainer::serialize( int32_t buffer_dim, uint8_t * buffer ) const
  {
    int32_t sz, available{ buffer_dim };

    int32_t nb = int32_to_buffer( static_cast<int32_t>( get_type() ), buffer, available );
    available -= nb;
    buffer += nb;

    switch ( get_type() )
    {
      case GC_type::NOTYPE: break;
      case GC_type::BOOL:
        nb = int8_to_buffer( _b() ? 1 : 0, buffer, available );
        buffer += nb;
        available -= nb;
        break;
      case GC_type::INTEGER:
        nb = int32_to_buffer( _i(), buffer, available );
        buffer += nb;
        available -= nb;
        break;
      case GC_type::LONG:
        nb = int64_to_buffer( _l(), buffer, available );
        buffer += nb;
        available -= nb;
        break;
      case GC_type::REAL:
        nb = double_to_buffer( _r(), buffer, available );
        buffer += nb;
        available -= nb;
        break;
      case GC_type::POINTER:
        nb = int64_to_buffer( static_cast<int64_t>( reinterpret_cast<intptr_t>( _p() ) ), buffer, available );
        buffer += nb;
        available -= nb;
        break;
      case GC_type::STRING:
        sz = to_i32( uint64_t( _s().length() ) + 1, "string length" );
        nb = int32_to_buffer( sz, buffer, available );
        buffer += nb;
        available -= nb;
        GC_assert( sz <= available, serialize_msg );
        memcpy( buffer, _s().c_str(), static_cast<size_t>( sz ) );
        buffer += sz;
        available -= sz;
        break;
      case GC_type::COMPLEX:
        nb = double_to_buffer( _c().real(), buffer, available );
        buffer += nb;
        available -= nb;
        nb = double_to_buffer( _c().imag(), buffer, available );
        buffer += nb;
        available -= nb;
        break;
      case GC_type::VEC_POINTER:
        nb = int32_to_buffer( to_i32( _v_p().size(), "container length" ), buffer, available );
        buffer += nb;
        available -= nb;
        for ( auto p : _v_p() )
        {
          nb = int64_to_buffer( static_cast<int64_t>( reinterpret_cast<intptr_t>( p ) ), buffer, available );
          buffer += nb;
          available -= nb;
        }
        break;
      case GC_type::VEC_BOOL:
        nb = int32_to_buffer( to_i32( _v_b().size(), "container length" ), buffer, available );
        buffer += nb;
        available -= nb;
        for ( auto b : _v_b() )
        {
          nb = int8_to_buffer( b ? 1 : 0, buffer, available );
          buffer += nb;
          available -= nb;
        }
        break;
      case GC_type::VEC_INTEGER:
        nb = int32_to_buffer( to_i32( _v_i().size(), "container length" ), buffer, available );
        buffer += nb;
        available -= nb;
        for ( auto & i : _v_i() )
        {
          nb = int32_to_buffer( i, buffer, available );
          buffer += nb;
          available -= nb;
        }
        break;
      case GC_type::VEC_LONG:
        nb = int32_to_buffer( to_i32( _v_l().size(), "container length" ), buffer, available );
        buffer += nb;
        available -= nb;
        for ( auto & i : _v_l() )
        {
          nb = int64_to_buffer( i, buffer, available );
          buffer += nb;
          available -= nb;
        }
        break;
      case GC_type::VEC_REAL:
        nb = int32_to_buffer( to_i32( _v_r().size(), "container length" ), buffer, available );
        buffer += nb;
        available -= nb;
        for ( auto & r : _v_r() )
        {
          nb = double_to_buffer( r, buffer, available );
          buffer += nb;
          available -= nb;
        }
        break;
      case GC_type::VEC_COMPLEX:
        nb = int32_to_buffer( to_i32( _v_c().size(), "container length" ), buffer, available );
        buffer += nb;
        available -= nb;
        for ( auto & c : _v_c() )
        {
          nb = double_to_buffer( c.real(), buffer, available );
          buffer += nb;
          available -= nb;
          nb = double_to_buffer( c.imag(), buffer, available );
          buffer += nb;
          available -= nb;
        }
        break;
      case GC_type::MAT_INTEGER:
        mat_count( _m_i() );  // dimensions fit int32 and size() == nr*nc
        nb = int32_to_buffer( to_i32( _m_i().num_rows(), "matrix dimension" ), buffer, available );
        buffer += nb;
        available -= nb;
        nb = int32_to_buffer( to_i32( _m_i().num_cols(), "matrix dimension" ), buffer, available );
        buffer += nb;
        available -= nb;
        for ( auto & i : _m_i() )
        {
          nb = int32_to_buffer( i, buffer, available );
          buffer += nb;
          available -= nb;
        }
        break;
      case GC_type::MAT_LONG:
        mat_count( _m_l() );  // dimensions fit int32 and size() == nr*nc
        nb = int32_to_buffer( to_i32( _m_l().num_rows(), "matrix dimension" ), buffer, available );
        buffer += nb;
        available -= nb;
        nb = int32_to_buffer( to_i32( _m_l().num_cols(), "matrix dimension" ), buffer, available );
        buffer += nb;
        available -= nb;
        for ( auto & i : _m_l() )
        {
          nb = int64_to_buffer( i, buffer, available );
          buffer += nb;
          available -= nb;
        }
        break;
      case GC_type::MAT_REAL:
        mat_count( _m_r() );  // dimensions fit int32 and size() == nr*nc
        nb = int32_to_buffer( to_i32( _m_r().num_rows(), "matrix dimension" ), buffer, available );
        buffer += nb;
        available -= nb;
        nb = int32_to_buffer( to_i32( _m_r().num_cols(), "matrix dimension" ), buffer, available );
        buffer += nb;
        available -= nb;
        for ( auto & r : _m_r() )
        {
          nb = double_to_buffer( r, buffer, available );
          buffer += nb;
          available -= nb;
        }
        break;
      case GC_type::MAT_COMPLEX:
        mat_count( _m_c() );  // dimensions fit int32 and size() == nr*nc
        nb = int32_to_buffer( to_i32( _m_c().num_rows(), "matrix dimension" ), buffer, available );
        buffer += nb;
        available -= nb;
        nb = int32_to_buffer( to_i32( _m_c().num_cols(), "matrix dimension" ), buffer, available );
        buffer += nb;
        available -= nb;
        for ( auto & c : _m_c() )
        {
          nb = double_to_buffer( c.real(), buffer, available );
          buffer += nb;
          available -= nb;
          nb = double_to_buffer( c.imag(), buffer, available );
          buffer += nb;
          available -= nb;
        }
        break;
      case GC_type::VEC_STRING:
        nb = int32_to_buffer( to_i32( _v_s().size(), "container length" ), buffer, available );
        buffer += nb;
        available -= nb;
        for ( auto & s : _v_s() )
        {
          sz = to_i32( uint64_t( s.length() ) + 1, "string length" );
          nb = int32_to_buffer( sz, buffer, available );
          buffer += nb;
          available -= nb;
          GC_assert( sz <= available, serialize_msg );
          memcpy( buffer, s.c_str(), static_cast<size_t>( sz ) );
          buffer += sz;
          available -= sz;
        }
        break;
      case GC_type::VECTOR:
        nb = int32_to_buffer( to_i32( _v().size(), "container length" ), buffer, available );
        buffer += nb;
        available -= nb;
        for ( auto & S : _v() )
        {
          nb = S.serialize( available, buffer );
          buffer += nb;
          available -= nb;
        }
        break;
      case GC_type::MAP:
        nb = int32_to_buffer( to_i32( _m().size(), "container length" ), buffer, available );
        buffer += nb;
        available -= nb;
        for ( auto & [fst, snd] : _m() )
        {
          sz = to_i32( uint64_t( fst.length() ) + 1, "key length" );
          nb = int32_to_buffer( sz, buffer, available );
          buffer += nb;
          available -= nb;
          GC_assert( sz <= available, serialize_msg );
          memcpy( buffer, fst.c_str(), static_cast<size_t>( sz ) );
          buffer += sz;
          available -= sz;
          nb = snd.serialize( available, buffer );
          buffer += nb;
          available -= nb;
        }
        break;
    }
    return buffer_dim - available;
  }

  int32_t GenericContainer::de_serialize( std::vector<uint8_t> const & buffer )
  {
    GC_assert(
      buffer.size() <= static_cast<std::size_t>( std::numeric_limits<int32_t>::max() ),
      "GenericContainer::de_serialize, buffer of {} bytes exceeds the int32 wire-format limit",
      buffer.size()
    );
    int32_t const sz{ static_cast<int32_t>( buffer.size() ) };
    return this->de_serialize( sz, buffer.data() );
  }

  //!
  //! Maximum nesting depth (VECTOR/MAP inside VECTOR/MAP) accepted by de_serialize.
  //! Matches the limit of the YAML reader.
  //!
  static constexpr int max_deserialize_depth{ 512 };

  //!
  //! Parse one container from the buffer into `out` (a freshly constructed,
  //! empty container owned by the caller).  Uses the public interface only.
  //!
  //! Memory: containers whose elements have a fixed size (vectors of numbers,
  //! matrices) are allocated only after checking that the remaining bytes can
  //! actually encode that many elements; containers with variable size
  //! elements (VECTOR, MAP, VEC_STRING) are grown while parsing, so the live
  //! memory is always proportional to the bytes really consumed (a claimed
  //! element count is never used to pre-size anything).
  //!
  static int32_t de_serialize_impl( GenericContainer & out, int32_t const buffer_dim, uint8_t const * buffer, int const depth )
  {
    GC_assert(
      depth <= max_deserialize_depth,
      "GenericContainer::de_serialize, nesting deeper than {} levels",
      max_deserialize_depth
    );

    int32_t nbyte{ 0 };

    auto const avail = [&]() -> int32_t { return buffer_dim - nbyte; };
    auto const adv   = [&]( int32_t const n ) {
      buffer += n;
      nbyte += n;
    };
    auto const rd_u8 = [&]() {
      uint8_t v;
      adv( buffer_to_uint8( buffer, avail(), &v ) );
      return v;
    };
    auto const rd_i32 = [&]() {
      int32_t v;
      adv( buffer_to_int32( buffer, avail(), &v ) );
      return v;
    };
    auto const rd_i64 = [&]() {
      int64_t v;
      adv( buffer_to_int64( buffer, avail(), &v ) );
      return v;
    };
    auto const rd_f64 = [&]() {
      double v;
      adv( buffer_to_double( buffer, avail(), &v ) );
      return v;
    };
    // length-prefixed, NUL terminated string
    auto const rd_str = [&]( char const * const what ) {
      int32_t const len{ rd_i32() };
      GC_assert( len > 0, "GenericContainer::de_serialize, invalid {} length", what );
      GC_assert( len <= avail(), deserialize_msg );
      string_type s( reinterpret_cast<char const *>( buffer ), static_cast<size_t>( len - 1 ) );
      adv( len );
      return s;
    };
    // element count; at least `min_elem` bytes per element must still be available
    auto const rd_count = [&]( uint64_t const min_elem ) {
      int32_t const n{ rd_i32() };
      GC_assert(
        n >= 0 && static_cast<uint64_t>( n ) <= static_cast<uint64_t>( avail() ) / min_elem,
        "GenericContainer::de_serialize, invalid or oversized vector size"
      );
      return n;
    };
    // matrix dimensions; overflow safe: nr, nc < 2^31 so nr*nc < 2^62
    auto const rd_dims = [&]( uint64_t const elem_size, std::size_t & nr, std::size_t & nc ) {
      int32_t const r{ rd_i32() };
      int32_t const c{ rd_i32() };
      GC_assert(
        r >= 0 && c >= 0 &&
          static_cast<uint64_t>( r ) * static_cast<uint64_t>( c ) <= static_cast<uint64_t>( avail() ) / elem_size,
        "GenericContainer::de_serialize, invalid or oversized matrix dimensions"
      );
      nr = static_cast<std::size_t>( r );
      nc = static_cast<std::size_t>( c );
    };

    int32_t const tag{ rd_i32() };
    GC_assert(
      tag >= 0 && tag <= static_cast<int32_t>( GC_type::MAP ),
      "GenericContainer::de_serialize, invalid type tag {}",
      tag
    );
    std::size_t nr{ 0 }, nc{ 0 };
    switch ( static_cast<TypeAllowed>( tag ) )
    {
      case GC_type::NOTYPE: break;
      case GC_type::BOOL: out.set_bool( rd_u8() > 0 ); break;
      case GC_type::INTEGER: out.set_int( rd_i32() ); break;
      case GC_type::LONG: out.set_long( rd_i64() ); break;
      case GC_type::REAL: out.set_real( rd_f64() ); break;
      case GC_type::POINTER: out.set_pointer( ptr_from_wire( rd_i64() ) ); break;
      case GC_type::STRING: out.set_string( rd_str( "string" ) ); break;
      case GC_type::COMPLEX:
      {
        double const re{ rd_f64() };
        double const im{ rd_f64() };
        out.set_complex( re, im );
        break;
      }
      case GC_type::VEC_POINTER:
      {
        int32_t const n{ rd_count( 8 ) };
        auto &        v{ out.set_vec_pointer( static_cast<std::size_t>( n ) ) };
        for ( auto & p : v ) p = ptr_from_wire( rd_i64() );
        break;
      }
      case GC_type::VEC_BOOL:
      {
        int32_t const n{ rd_count( 1 ) };
        auto &        v{ out.set_vec_bool( static_cast<std::size_t>( n ) ) };
        for ( int32_t i = 0; i < n; ++i ) v[static_cast<std::size_t>( i )] = rd_u8() > 0;
        break;
      }
      case GC_type::VEC_INTEGER:
      {
        int32_t const n{ rd_count( sizeof( int_type ) ) };
        auto &        v{ out.set_vec_int( static_cast<std::size_t>( n ) ) };
        for ( auto & e : v ) e = rd_i32();
        break;
      }
      case GC_type::VEC_LONG:
      {
        int32_t const n{ rd_count( sizeof( long_type ) ) };
        auto &        v{ out.set_vec_long( static_cast<std::size_t>( n ) ) };
        for ( auto & e : v ) e = rd_i64();
        break;
      }
      case GC_type::VEC_REAL:
      {
        int32_t const n{ rd_count( sizeof( real_type ) ) };
        auto &        v{ out.set_vec_real( static_cast<std::size_t>( n ) ) };
        for ( auto & e : v ) e = rd_f64();
        break;
      }
      case GC_type::VEC_COMPLEX:
      {
        int32_t const n{ rd_count( sizeof( complex_type ) ) };
        auto &        v{ out.set_vec_complex( static_cast<std::size_t>( n ) ) };
        for ( auto & c : v )
        {
          double const re{ rd_f64() };
          double const im{ rd_f64() };
          c = complex_type( re, im );
        }
        break;
      }
      case GC_type::MAT_INTEGER:
      {
        rd_dims( sizeof( int_type ), nr, nc );
        auto & m{ out.set_mat_int( nr, nc ) };
        for ( auto & e : m ) e = rd_i32();
        break;
      }
      case GC_type::MAT_LONG:
      {
        rd_dims( sizeof( long_type ), nr, nc );
        auto & m{ out.set_mat_long( nr, nc ) };
        for ( auto & e : m ) e = rd_i64();
        break;
      }
      case GC_type::MAT_REAL:
      {
        rd_dims( sizeof( real_type ), nr, nc );
        auto & m{ out.set_mat_real( nr, nc ) };
        for ( auto & e : m ) e = rd_f64();
        break;
      }
      case GC_type::MAT_COMPLEX:
      {
        rd_dims( sizeof( complex_type ), nr, nc );
        auto & m{ out.set_mat_complex( nr, nc ) };
        for ( auto & c : m )
        {
          double const re{ rd_f64() };
          double const im{ rd_f64() };
          c = complex_type( re, im );
        }
        break;
      }
      case GC_type::VEC_STRING:
      {
        int32_t const n{ rd_count( 5 ) };  // length (4) + at least the NUL
        auto &        v{ out.set_vec_string( 0 ) };
        for ( int32_t i = 0; i < n; ++i ) v.emplace_back( rd_str( "string" ) );
        break;
      }
      case GC_type::VECTOR:
      {
        int32_t const n{ rd_count( 4 ) };  // at least the type tag
        auto &        v{ out.set_vector( 0 ) };
        for ( int32_t i = 0; i < n; ++i )
        {
          v.emplace_back();
          adv( de_serialize_impl( v.back(), avail(), buffer, depth + 1 ) );
        }
        break;
      }
      case GC_type::MAP:
      {
        int32_t const n{ rd_count( 9 ) };  // key length (4) + NUL + value tag (4)
        auto &        m{ out.set_map() };
        for ( int32_t i = 0; i < n; ++i )
        {
          string_type      key{ rd_str( "key" ) };
          GenericContainer child;
          adv( de_serialize_impl( child, avail(), buffer, depth + 1 ) );
          // construct in place (a duplicate key keeps "last wins"): no move-assignment, hence no tree walk
          m.insert_or_assign( std::move( key ), std::move( child ) );
        }
        break;
      }
    }
    GC_assert( nbyte <= buffer_dim, "GenericContainer::de_serialize, buffer overflow" );
    return nbyte;
  }

  //!
  //! Strong exception guarantee: the buffer is parsed into a temporary which
  //! replaces `*this` only when the whole buffer has been read successfully.
  //! On failure `*this` is left untouched.
  //!
  int32_t GenericContainer::de_serialize( int32_t buffer_dim, uint8_t const * buffer )
  {
    GenericContainer tmp;
    int32_t const    nbyte{ de_serialize_impl( tmp, buffer_dim, buffer, 1 ) };
    m_data = std::move( tmp.m_data );  // tmp is private: install without the overlap walk of operator=
    return nbyte;
  }

}  // namespace GC_namespace

//
// eof: GenericContainerSerialize.cc
//
