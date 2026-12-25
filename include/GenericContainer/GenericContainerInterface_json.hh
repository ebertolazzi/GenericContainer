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

#ifndef GENERIC_CONTAINER_INTERFACE_JSON_HH
#define GENERIC_CONTAINER_INTERFACE_JSON_HH

#include "GenericContainer.hh"

#include <fstream>

namespace GC_namespace
{

  using std::ifstream;

  //!
  //! \brief Read a JSON file into a `GenericContainer`.
  //!
  //! \param[in]  file_name Path of the JSON file.
  //! \param[out] gc        Container receiving the data (cleared before parsing; untouched if the file cannot be opened).
  //! \return `false` if the file cannot be opened or the parsing fails (message on stderr), `true` otherwise.
  //!
  inline bool file_JSON_to_GC( string_view file_name, GenericContainer & gc )
  {
    // a string_view need not be NUL-terminated: never pass data() as a C string
    ifstream stream{ std::string( file_name ) };
    if ( !stream ) return false;
    gc.clear();
    return gc.from_json( stream );
  }

  //!
  //! \brief Parse JSON read from a stream into a `GenericContainer`.
  //!
  //! \param[in]  stream Input stream with the JSON text.
  //! \param[out] gc     Container receiving the data (cleared before parsing).
  //! \return `true` on success, `false` if the parsing fails (message on stderr).
  //!
  inline bool JSON_to_GC( istream_type & stream, GenericContainer & gc )
  {
    gc.clear();
    return gc.from_json( stream );
  }

  //!
  //! \brief Parse a JSON string into a `GenericContainer`.
  //!
  //! \param[in]  data JSON text.
  //! \param[out] gc   Container receiving the data (cleared before parsing).
  //! \return `true` on success, `false` if the parsing fails (message on stderr).
  //!
  inline bool JSON_to_GC( string const & data, GenericContainer & gc )
  {
    gc.clear();
    return gc.from_json( data );
  }

  //!
  //! \brief Parse JSON text split in chunks into a `GenericContainer`.
  //!
  //! The chunks are concatenated, in order, before parsing.
  //!
  //! \param[in]  chunks JSON text pieces.
  //! \param[out] gc     Container receiving the data (cleared before parsing).
  //! \return `true` on success, `false` if the parsing fails (message on stderr).
  //!
  inline bool JSON_to_GC( vec_string_type const & chunks, GenericContainer & gc )
  {
    string_type json;
    for ( auto const & chunk : chunks ) json += chunk;
    gc.clear();
    return gc.from_json( json );
  }

  //!
  //! \brief Write a `GenericContainer` as JSON text into a string.
  //!
  //! \param[in]  gc  Container to serialize.
  //! \param[out] res String receiving the JSON text (overwritten).
  //!
  inline void GC_to_JSON( GenericContainer const & gc, std::string & res )
  {
    res = gc.to_json();
  }

  //!
  //! \brief Write a `GenericContainer` as JSON text onto a stream.
  //!
  //! \param[in]  gc     Container to serialize.
  //! \param[out] stream Output stream.
  //!
  inline void GC_to_JSON( GenericContainer const & gc, ostream_type & stream )
  {
    gc.to_json( stream );
  }

  //!
  //! \brief Write a `GenericContainer` as JSON text into a vector of strings.
  //!
  //! \param[in]  gc     Container to serialize.
  //! \param[out] chunks Vector replaced by a single element holding the whole JSON text.
  //!
  inline void GC_to_JSON( GenericContainer const & gc, vec_string_type & chunks )
  {
    chunks.assign( 1, gc.to_json() );
  }

}  // namespace GC_namespace

#endif
