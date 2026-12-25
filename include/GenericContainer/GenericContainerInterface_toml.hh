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

#pragma once

#ifndef GENERIC_CONTAINER_INTERFACE_TOML_HH
#define GENERIC_CONTAINER_INTERFACE_TOML_HH

#ifdef __clang__
#pragma clang diagnostic ignored "-Wpoison-system-directories"
#endif

#include "GenericContainer.hh"

#include <fstream>

namespace GC_namespace
{

  using std::ifstream;

  //!
  //! \addtogroup TOML
  //!
  //! \par Round trip notes
  //! - TOML has a single integer type: integers that fit in 32 bits are read as `INTEGER`, the
  //!   others as `LONG`. A `LONG` / `VEC_LONG` / `MAT_LONG` whose values all fit in 32 bits
  //!   therefore comes back as `INTEGER` / `VEC_INTEGER` / `MAT_INTEGER` (same numeric values).
  //! - A table with the single key `$complex` (`[ re, im ]`), `$vec_complex`
  //!   (`{ $data_real, $data_imag }`) or `$mat_integer`, `$mat_long`, `$mat_real`, `$mat_complex`
  //!   (`{ $nrows, $ncols, $data... }`) is decoded as the tagged value, because that is how those
  //!   values are written. This holds at any level and also for the document root (a document
  //!   made of the single key `$complex` is read as a complex number): a GC map that happens to have
  //!   exactly such a key reads back as the tagged value; a malformed tag is read as an ordinary
  //!   map. (`$real` is a JSON-only tag, TOML has native `nan` / `inf`.) TOML has no null: a
  //!   `NOTYPE` map value is omitted.
  //!
  //! @{

  //!
  //! Convert a TOML file  to a `GenericContainer`.
  //!
  //! This function reads TOML data from the provided input stream and
  //! populates the given `GenericContainer` with the parsed data.
  //!
  //! \param[in]  file_name Input file name containing TOML data.
  //! \param[out] gc        The `GenericContainer` to be populated.
  //! \return     true      if the conversion was successful, false otherwise.
  //!
  inline bool file_TOML_to_GC( string_view file_name, GenericContainer & gc )
  {
    ifstream stream{ std::string( file_name ) };
    gc.clear();
    if ( !stream ) return false;  // cannot open the file (an empty stream is not a valid document here)
    return gc.from_toml( stream );
  }

  //!
  //! Convert a TOML file stream to a `GenericContainer`.
  //!
  //! This function reads TOML data from the provided input stream and
  //! populates the given `GenericContainer` with the parsed data.
  //!
  //! \param[in]  stream Input stream containing TOML data.
  //! \param[out] gc     The `GenericContainer` to be populated.
  //! \return     true   if the conversion was successful, false otherwise.
  //!
  inline bool TOML_to_GC( istream_type & stream, GenericContainer & gc )
  {
    gc.clear();
    return gc.from_toml( stream );
  }

  //!
  //! Convert a TOML string to a `GenericContainer`.
  //!
  //! This function parses the given TOML string and populates the
  //! specified `GenericContainer` with the resulting data.
  //!
  //! \param[in]  DATA The TOML string to parse.
  //! \param[out] gc   The `GenericContainer` to be populated.
  //! \return     true if the conversion was successful, false otherwise.
  //!
  inline bool TOML_to_GC( string const & DATA, GenericContainer & gc )
  {
    istringstream stream( DATA );
    gc.clear();
    return gc.from_toml( stream );
  }

  //!
  //! Convert a `GenericContainer` to a TOML string.
  //!
  //! \param[in]  gc  The `GenericContainer` to convert.
  //! \param[out] res String that receives the TOML text (empty on failure).
  //! \return `true` on success, `false` if the container has no TOML representation
  //!         (see `GenericContainer::to_toml`); `res` is then empty.
  //!
  inline bool GC_to_TOML( GenericContainer const & gc, std::string & res )
  {
    ostringstream stream;
    bool const    ok{ gc.to_toml( stream ) };
    res = ok ? stream.str() : std::string();
    return ok;
  }

  //!
  //! Convert a `GenericContainer` to a TOML file stream.
  //!
  //! This function converts the contents of the provided `GenericContainer`
  //! into TOML format and writes it to the specified output stream.
  //!
  //! \param[in]  gc     The `GenericContainer` to convert.
  //! \param[out] stream Output stream to write the TOML data.
  //! \return `true` on success, `false` if the container has no TOML representation
  //!         (nothing is written to `stream` in that case).
  //!
  inline bool GC_to_TOML( GenericContainer const & gc, ostream_type & stream )
  {
    return gc.to_toml( stream );
  }

  //!
  //! @}
  //!
}  // namespace GC_namespace

#endif
