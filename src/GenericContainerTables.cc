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
// file: GenericContainerTables.cc
//

#ifdef _MSC_VER
#pragma warning( disable : 4661 )
#endif

#include "GenericContainer/GenericContainer.hh"
#include <iomanip>
#include <string>

namespace GC_namespace
{

#ifndef DOXYGEN_SHOULD_SKIP_THIS
  using namespace std;

  // Validate the input of the table writers and return the number of rows.
  // Fails with a clear message instead of reading out of bounds.
  static std::size_t check_table_columns( vec_string_type const & headers, vector_type const & data, string_view const who )
  {
    GC_assert(
      headers.size() == data.size(),
      "{}: number of headers ({}) differs from the number of columns ({})",
      who, headers.size(), data.size()
    );
    if ( data.empty() ) return 0;
    std::size_t const nrow{ data[0].get_num_elements() };
    for ( std::size_t icol{ 1 }; icol < data.size(); ++icol )
    {
      GC_assert(
        data[icol].get_num_elements() == nrow,
        "{}: column {} (`{}') has {} elements but column 0 has {}",
        who, icol, headers[icol], data[icol].get_num_elements(), nrow
      );
    }
    return nrow;
  }

  static void check_table_columns( vec_string_type const & headers, mat_real_type const & data, string_view const who )
  {
    GC_assert(
      headers.size() == data.num_cols(),
      "{}: number of headers ({}) differs from the number of columns ({})",
      who, headers.size(), data.num_cols()
    );
  }

  void write_table(
    vec_string_type const & headers,
    vector_type const &     data,
    ostream_type &          stream,
    char const              delimiter )
  {
    auto const nrow{ check_table_columns( headers, data, "write_table" ) };
    auto const ncol{ static_cast<std::size_t>( headers.size() ) };

    if ( ncol == 0 ) return;

    stream << headers[0];
    for ( std::size_t icol{ 1 }; icol < ncol; ++icol ) stream << delimiter << headers[icol];
    stream << '\n';

    for ( std::size_t row{ 0 }; row < nrow; ++row )
    {
      stream << data[0].get_number_at( row );
      for ( std::size_t icol{ 1 }; icol < ncol; ++icol ) stream << delimiter << data[icol].get_number_at( row );
      stream << '\n';
    }
  }

  void write_table(
    vec_string_type const & headers,
    mat_real_type const &   data,
    ostream_type &          stream,
    char const              delimiter )
  {
    check_table_columns( headers, data, "write_table" );
    auto const ncol{ ( data.num_cols() ) };
    auto const nrow{ ( data.num_rows() ) };

    if ( ncol == 0 ) return;

    stream << headers[0];
    for ( std::size_t icol{ 1 }; icol < ncol; ++icol ) stream << delimiter << headers[icol];
    stream << '\n';

    for ( std::size_t row{ 0 }; row < nrow; ++row )
    {
      stream << data( row, 0 );
      for ( std::size_t icol{ 1 }; icol < ncol; ++icol ) stream << delimiter << data( row, icol );
      stream << '\n';
    }
  }

  void write_table_formatted( vec_string_type const & headers, vector_type const & data, ostream_type & stream )
  {
    auto const nrow{ check_table_columns( headers, data, "write_table_formatted" ) };
    auto const ncol{ static_cast<std::size_t>( headers.size() ) };

    if ( ncol == 0 ) return;

    // calcolo lunghezza massima stringhe headers
    std::size_t ml{ 0 };
    auto     is{ headers.begin() };
    for ( ; is != headers.end(); ++is )
      if ( ml < is->length() ) ml = static_cast<std::size_t>( is->length() );
    // taglio a lunghezza min/max
    if ( ml < 8 )
      ml = 8;
    else if ( ml > 20 )
      ml = 20;

    string const line{ string_type( ncol * ( ml + 1 ) - 1, '-' ) };

    is = headers.begin();
    stream << std::setw( static_cast<int>( ml ) ) << is->c_str();
    for ( ++is; is != headers.end(); ++is ) stream << " " << std::setw( static_cast<int>( ml ) ) << is->c_str();
    stream << '\n' << line << '\n';

    for ( std::size_t row{ 0 }; row < nrow; ++row )
    {
      stream << std::setw( static_cast<int>( ml ) ) << data[0].get_number_at( row );
      for ( std::size_t icol{ 1 }; icol < ncol; ++icol )
        stream << " " << std::setw( static_cast<int>( ml ) ) << data[icol].get_number_at( row );
      stream << '\n';
    }
    stream << line << '\n';
  }

  void write_table_formatted( vec_string_type const & headers, mat_real_type const & data, ostream_type & stream )
  {
    check_table_columns( headers, data, "write_table_formatted" );
    auto const ncol{ ( data.num_cols() ) };
    auto const nrow{ ( data.num_rows() ) };

    if ( ncol == 0 ) return;

    // calcolo lunghezza massima stringhe headers
    std::size_t ml{ 0 };
    auto     is{ headers.begin() };
    for ( ; is != headers.end(); ++is )
      if ( ml < is->length() ) ml = static_cast<std::size_t>( is->length() );
    // taglio a lunghezza min/max
    if ( ml < 8 )
      ml = 8;
    else if ( ml > 20 )
      ml = 20;

    string const line{ string_type( ncol * ( ml + 1 ) - 1, '-' ) };

    is = headers.begin();
    stream << std::setw( static_cast<int>( ml ) ) << is->c_str();
    for ( ++is; is != headers.end(); ++is ) stream << " " << std::setw( static_cast<int>( ml ) ) << is->c_str();
    stream << '\n' << line << '\n';

    for ( std::size_t row{ 0 }; row < nrow; ++row )
    {
      stream << std::setw( static_cast<int>( ml ) ) << data( row, 0 );
      for ( std::size_t icol{ 1 }; icol < ncol; ++icol )
        stream << " " << std::setw( static_cast<int>( ml ) ) << data( row, icol );
      stream << '\n';
    }
    stream << line << '\n';
  }

#endif
}  // namespace GC_namespace

//
// eof: GenericContainerTables.cc
//
