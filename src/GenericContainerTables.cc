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
#include <charconv>
#include <iomanip>
#include <string>

namespace GC_namespace
{

#ifndef DOXYGEN_SHOULD_SKIP_THIS
  using namespace std;

  // Write a real number with the shortest decimal representation that reads
  // back to the same double (std::to_chars).  The stream is only written to:
  // its precision, flags and locale are neither used nor modified, so the
  // caller's stream state is preserved.
  static void put_real( ostream_type & stream, real_type const value )
  {
    char       buf[64];
    auto const res{ std::to_chars( buf, buf + sizeof( buf ), value ) };
    stream.write( buf, res.ptr - buf );
  }

  // A table column must be a numeric vector (or matrix, read as a flat vector)
  // or a VECTOR of numeric scalars.  A scalar is NOT accepted as a 1-element
  // column: it used to pass validation and fail later in the middle of the
  // output, now it is rejected up front, before anything is written.
  static void check_table_column( GenericContainer const & col, std::size_t const icol, string_view const who )
  {
    switch ( col.get_type() )
    {
      case GC_type::VEC_BOOL:
      case GC_type::VEC_INTEGER:
      case GC_type::VEC_LONG:
      case GC_type::VEC_REAL:
      case GC_type::MAT_INTEGER:
      case GC_type::MAT_LONG:
      case GC_type::MAT_REAL: return;
      case GC_type::VECTOR:
      {
        std::size_t k{ 0 };
        for ( auto const & e : col.get_vector() )
        {
          switch ( e.get_type() )
          {
            case GC_type::BOOL:
            case GC_type::INTEGER:
            case GC_type::LONG:
            case GC_type::REAL: break;
            default:
              GC_assert(
                false,
                "{}: column {} element {} has type {} which is not a number",
                who, icol, k, to_string( e.get_type() )
              );
          }
          ++k;
        }
        return;
      }
      default:
        GC_assert(
          false,
          "{}: column {} has type {}: columns must be numeric vectors or matrices (a scalar is not a column)",
          who, icol, to_string( col.get_type() )
        );
    }
  }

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
    for ( std::size_t icol{ 0 }; icol < data.size(); ++icol ) check_table_column( data[icol], icol, who );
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

  // The headers written by write_table must be read back by read_formatted_data /
  // read_formatted_data2 as the same columns.  The reader splits the header line at
  // the delimiters it is given, trims blanks and drops empty tokens, and strips
  // comments (default comment characters `#` and `%`: a comment starts at such a
  // character which is first on the line or preceded by a blank).  Therefore a header
  // is rejected if it is empty, if it contains a line break, if it contains the
  // delimiter actually used, if it contains a `#`, or if it starts with `%`.  Other
  // white space (a space inside `time [s]`) is rejected only when the delimiter is
  // itself white space: with a non blank delimiter the table is read back correctly
  // by passing the same delimiter to the reader (the default `" \t"` of
  // read_formatted_data would split such a header).  A `%` inside a word (`eff%`) is
  // not a comment and is accepted.
  static void check_table_headers( vec_string_type const & headers, char const delimiter, string_view const who )
  {
    bool const blank_delimiter{
      delimiter == ' '  || delimiter == '\t' || delimiter == '\n' ||
      delimiter == '\r' || delimiter == '\v' || delimiter == '\f'
    };
    std::size_t icol{ 0 };
    for ( auto const & h : headers )
    {
      GC_assert( !h.empty(), "{}: header {} is empty", who, icol );
      for ( char const ch : h )
      {
        bool const eol{ ch == '\n' || ch == '\r' };
        bool const blank{ ch == ' ' || ch == '\t' || ch == '\v' || ch == '\f' };
        GC_assert(
          ch != delimiter && !eol && ch != '#' && !( blank && blank_delimiter ),
          "{}: header {} (`{}') contains the delimiter, a line break or `#' and would not be read back as a single column",
          who, icol, h
        );
      }
      GC_assert( h[0] != '%', "{}: header {} (`{}') starts with the comment character `%'", who, icol, h );
      ++icol;
    }
  }

  void write_table(
    vec_string_type const & headers,
    vector_type const &     data,
    ostream_type &          stream,
    char const              delimiter )
  {
    auto const nrow{ check_table_columns( headers, data, "write_table" ) };
    check_table_headers( headers, delimiter, "write_table" );
    auto const ncol{ static_cast<std::size_t>( headers.size() ) };

    if ( ncol == 0 ) return;

    stream << headers[0];
    for ( std::size_t icol{ 1 }; icol < ncol; ++icol ) stream << delimiter << headers[icol];
    stream << '\n';

    for ( std::size_t row{ 0 }; row < nrow; ++row )
    {
      put_real( stream, data[0].get_number_at( row ) );
      for ( std::size_t icol{ 1 }; icol < ncol; ++icol )
      {
        stream << delimiter;
        put_real( stream, data[icol].get_number_at( row ) );
      }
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
    check_table_headers( headers, delimiter, "write_table" );
    auto const ncol{ ( data.num_cols() ) };
    auto const nrow{ ( data.num_rows() ) };

    if ( ncol == 0 ) return;

    stream << headers[0];
    for ( std::size_t icol{ 1 }; icol < ncol; ++icol ) stream << delimiter << headers[icol];
    stream << '\n';

    for ( std::size_t row{ 0 }; row < nrow; ++row )
    {
      put_real( stream, data( row, 0 ) );
      for ( std::size_t icol{ 1 }; icol < ncol; ++icol )
      {
        stream << delimiter;
        put_real( stream, data( row, icol ) );
      }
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
