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

#ifndef GENERIC_CONTAINER_INTERFACE_YAML_HH
#define GENERIC_CONTAINER_INTERFACE_YAML_HH

#ifdef __clang__
#pragma clang diagnostic ignored "-Wpoison-system-directories"
#endif

#include "GenericContainer.hh"

#include <fstream>

namespace GC_namespace
{

  using std::ifstream;

  //!
  //! \addtogroup YAML
  //!
  //! \par Round trip notes
  //! - YAML has a single integer type: integers that fit in 32 bits are read as `INTEGER`, the
  //!   others as `LONG`. A `LONG` / `VEC_LONG` / `MAT_LONG` whose values all fit in 32 bits
  //!   therefore comes back as `INTEGER` / `VEC_INTEGER` / `MAT_INTEGER` (same numeric values).
  //! - A map with the single key `$complex` (a pair of numbers) or `$mat_integer`, `$mat_long`,
  //!   `$mat_real`, `$mat_complex` (`[ nrows, ncols ]` with a zero dimension) is decoded as the
  //!   tagged value (complex number, matrix without entries), because that is how those values are
  //!   written: a GC map that happens to have exactly such a key reads back as the tagged value.
  //!   (`$real` is a JSON-only tag, YAML writes `.nan`, `.inf` natively.)
  //! - Strings that are not valid UTF-8 are written by `to_yaml` with every invalid byte sequence
  //!   replaced by U+FFFD (lossy, like the JSON bridge); the input of `from_yaml` must be valid UTF-8
  //!   without NUL bytes (UTF-16/32 are rejected).
  //! - `from_yaml` accepts a single document: an input with several documents (`---` separated)
  //!   fails (`false` and a message on `std::cerr`) instead of silently dropping the others.
  //! - `from_yaml` limits untrusted input: nesting depth 512, 4194304 materialised nodes and 256 MiB
  //!   of materialised scalar bytes (aliases are expanded when converting, so a "billion laughs"
  //!   document is rejected); on failure the target is left untouched.
  //!
  //! @{

  //!
  //! Convert a YAML file  to a `GenericContainer`.
  //!
  //! This function reads YAML data from the provided input stream and
  //! populates the given `GenericContainer` with the parsed data.
  //!
  //! \param[in]  file_name Input file name containing YAML data.
  //! \param[out] gc        The `GenericContainer` to be populated.
  //! \return     true      if the conversion was successful, false otherwise.
  //!
  inline bool file_YAML_to_GC( string_view file_name, GenericContainer & gc )
  {
    ifstream stream{ std::string( file_name ) };
    gc.clear();
    if ( !stream ) return false;  // cannot open the file (an empty stream is not a valid document here)
    return gc.from_yaml( stream );
  }

  //!
  //! Convert a YAML file stream to a `GenericContainer`.
  //!
  //! This function reads YAML data from the provided input stream and
  //! populates the given `GenericContainer` with the parsed data.
  //!
  //! \param[in]  stream Input stream containing YAML data.
  //! \param[out] gc     The `GenericContainer` to be populated.
  //! \return     true   if the conversion was successful, false otherwise.
  //!
  inline bool YAML_to_GC( istream_type & stream, GenericContainer & gc )
  {
    gc.clear();
    return gc.from_yaml( stream );
  }

  //!
  //! Convert a YAML string to a `GenericContainer`.
  //!
  //! This function parses the given YAML string and populates the
  //! specified `GenericContainer` with the resulting data.
  //!
  //! \param[in]  DATA The YAML string to parse.
  //! \param[out] gc   The `GenericContainer` to be populated.
  //! \return     true if the conversion was successful, false otherwise.
  //!
  inline bool YAML_to_GC( string const & DATA, GenericContainer & gc )
  {
    istringstream stream( DATA );
    gc.clear();
    return gc.from_yaml( stream );
  }

  //!
  //! Convert a `GenericContainer` to a YAML string.
  //!
  //! \param[in]  gc  The `GenericContainer` to convert.
  //! \param[out] res String that receives the YAML text (empty on failure).
  //! \return `true` on success, `false` if the conversion failed (`res` is then empty).
  //!
  inline bool GC_to_YAML( GenericContainer const & gc, std::string & res )
  {
    try
    {
      ostringstream stream;
      gc.to_yaml( stream );
      res = stream.str();
      return true;
    }
    catch ( ... )
    {
      res.clear();
      return false;
    }
  }

  //!
  //! Convert a `GenericContainer` to a YAML file stream.
  //!
  //! This function converts the contents of the provided `GenericContainer`
  //! into YAML format and writes it to the specified output stream.
  //!
  //! \param[in]  gc     The `GenericContainer` to convert.
  //! \param[out] stream Output stream to write the YAML data.
  //! \return `true` if the stream is still in a good state after the write.
  //!
  inline bool GC_to_YAML( GenericContainer const & gc, ostream_type & stream )
  {
    gc.to_yaml( stream );
    return static_cast<bool>( stream );
  }

  //!
  //! @}
  //!
}  // namespace GC_namespace

#endif
