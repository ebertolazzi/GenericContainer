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
// file: GenericContainerCollapse.cc
//

#ifdef _MSC_VER
#pragma warning( disable : 4661 )
#endif

#include "GenericContainer/GenericContainer.hh"
#include <iomanip>
#include <cmath>

#ifdef __clang__
#pragma clang diagnostic ignored "-Wc++98-compat"
#pragma clang diagnostic ignored "-Wexit-time-destructors"
#pragma clang diagnostic ignored "-Wglobal-constructors"
#endif

namespace GC_namespace
{

  /*
  //   _                                 _
  //  | |_ ___     _   _  __ _ _ __ ___ | |
  //  | __/ _ \   | | | |/ _` | '_ ` _ \| |
  //  | || (_) |  | |_| | (_| | | | | | | |
  //   \__\___/____\__, |\__,_|_| |_| |_|_|
  //         |_____|___/
  */

  void GenericContainer::collapse()
  {
    switch ( get_type() )
    {
      case GC_type::MAP:
      {
        map_type & M{ _m() };
        for ( auto & [fst, snd] : M ) snd.collapse();
        break;
      }
      case GC_type::VECTOR:
      {
        // posso collassare solo i vettori
        vector_type & v{ _v() };
        if ( v.empty() ) break;  // empty vector nothing to do
        // Numeric lattice bool < int < long < real < complex. `rank` is the join of
        // all elements (the smallest type that can hold every element), `any_vec`
        // tells whether some element is itself a vector (result is then a matrix).
        int      rank{ -1 };
        bool     any_vec{ false };
        bool     numeric_only{ true };
        bool     can_collapse{ true };
        bool     all_string{ true };
        int_type last_nelem{ -1 };
        for ( auto & vi : v )
        {
          vi.collapse();
          // get type
          auto ti{ vi.get_type() };
          if ( ti != GC_type::STRING ) all_string = false;
          {
            int  r{ -1 };
            bool is_vec{ false };
            switch ( ti )
            {
              case GC_type::BOOL: r = 0; break;
              case GC_type::INTEGER: r = 1; break;
              case GC_type::LONG: r = 2; break;
              case GC_type::REAL: r = 3; break;
              case GC_type::COMPLEX: r = 4; break;
              case GC_type::VEC_BOOL: r = 0; is_vec = true; break;
              case GC_type::VEC_INTEGER: r = 1; is_vec = true; break;
              case GC_type::VEC_LONG: r = 2; is_vec = true; break;
              case GC_type::VEC_REAL: r = 3; is_vec = true; break;
              case GC_type::VEC_COMPLEX: r = 4; is_vec = true; break;
              default: numeric_only = false; break;
            }
            if ( r > rank ) rank = r;
            if ( is_vec ) any_vec = true;
          }
          int_type ne{ static_cast<int_type>( vi.get_num_elements() ) };
          if ( last_nelem >= 0 && can_collapse ) { can_collapse = last_nelem == ne; }
          last_nelem = ne;
        }
        if ( !can_collapse ) break;
        if ( all_string )
        {
          vec_string_type tmp;
          tmp.reserve( v.size() );
          for ( auto & vi : v ) tmp.emplace_back( vi.get_string( "GenericContainer::collapse()" ) );
          *this = tmp;
          break;
        }
        if ( !numeric_only ) break;  // strings/pointers/maps/matrices/empty: leave as is
        // target chosen from the lattice join, not from the enum order
        static constexpr GC_type scalar_target[]{
          GC_type::BOOL, GC_type::INTEGER, GC_type::LONG, GC_type::REAL, GC_type::COMPLEX
        };
        static constexpr GC_type vec_target[]{
          GC_type::VEC_BOOL, GC_type::VEC_INTEGER, GC_type::VEC_LONG, GC_type::VEC_REAL, GC_type::VEC_COMPLEX
        };
        switch ( any_vec ? vec_target[rank] : scalar_target[rank] )
        {
          case GC_type::BOOL:
          {
            vec_bool_type tmp;
            tmp.reserve( v.size() );
            for ( auto & vi : v ) tmp.push_back( vi.get_bool() );
            *this = tmp;  // sovrascrive
            break;
          }
          case GC_type::INTEGER:
          {
            vec_int_type tmp;
            this->copyto_vec_int( tmp );
            *this = tmp;
            break;
          }
          case GC_type::LONG:
          {
            vec_long_type tmp;
            this->copyto_vec_long( tmp );
            *this = tmp;
            break;
          }
          case GC_type::REAL:
          {
            vec_real_type tmp;
            this->copyto_vec_real( tmp );
            *this = tmp;
            break;
          }
          case GC_type::COMPLEX:
          {
            vec_complex_type tmp;
            this->copyto_vec_complex( tmp );
            *this = tmp;
            break;
          }
          case GC_type::VEC_INTEGER:
          {
            auto         NR{ static_cast<std::size_t>( last_nelem ) };
            auto         NC{ static_cast<std::size_t>( v.size() ) };
            mat_int_type M( NR, NC );
            for ( std::size_t j{ 0 }; j < NC; ++j )
            {
              vec_int_type C;
              v[j].copyto_vec_int( C );
              for ( std::size_t i{ 0 }; i < NR; ++i ) M( i, j ) = C[i];
            }
            *this = M;
            break;
          }
          case GC_type::VEC_LONG:
          {
            auto          NR{ static_cast<std::size_t>( last_nelem ) };
            auto          NC{ static_cast<std::size_t>( v.size() ) };
            mat_long_type M( NR, NC );
            for ( std::size_t j{ 0 }; j < NC; ++j )
            {
              vec_long_type C;
              v[j].copyto_vec_long( C );
              for ( std::size_t i{ 0 }; i < NR; ++i ) M( i, j ) = C[i];
            }
            *this = M;
            break;
          }
          case GC_type::VEC_REAL:
          {
            auto          NR{ static_cast<std::size_t>( last_nelem ) };
            auto          NC{ static_cast<std::size_t>( v.size() ) };
            mat_real_type M( NR, NC );
            for ( std::size_t j{ 0 }; j < NC; ++j )
            {
              vec_real_type C;
              v[j].copyto_vec_real( C );
              for ( std::size_t i{ 0 }; i < NR; ++i ) M( i, j ) = C[i];
            }
            *this = M;
            break;
          }
          case GC_type::VEC_COMPLEX:
          {
            auto             NR{ static_cast<std::size_t>( last_nelem ) };
            auto             NC{ static_cast<std::size_t>( v.size() ) };
            mat_complex_type M( NR, NC );
            for ( std::size_t j{ 0 }; j < NC; ++j )
            {
              vec_complex_type C;
              v[j].copyto_vec_complex( C );
              for ( std::size_t i{ 0 }; i < NR; ++i ) M( i, j ) = C[i];
            }
            *this = M;
            break;
          }
          default: break;
        }
        break;
      }
      default: break;
    }
  }
}  // namespace GC_namespace

//
// eof: GenericContainerCollapse.cc
//
