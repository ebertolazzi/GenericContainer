/****************************************************************************\
  Copyright (c) Enrico Bertolazzi 2014
  See file license.txt
\****************************************************************************/

#pragma once

#ifndef GENERIC_CONTAINER_INTERFACE_MATLAB_HH
#define GENERIC_CONTAINER_INTERFACE_MATLAB_HH

#ifndef GENERIC_CONTAINER_HH
#include "GenericContainer.hh"
#endif
#include "mex.h"

namespace GC_namespace
{

  //!
  //! Convert an `mxArray` to a `GenericContainer`.
  //! Throws `std::runtime_error` for unsupported data (N-D numeric, logical and
  //! char arrays, uint64 values above INT64_MAX, unsupported classes): the
  //! caller must catch it before returning from `mexFunction`.
  //!
  //! Mapping: scalars become `bool_type`, `int_type` (int8..int32, uint8,
  //! uint16), `long_type` (int64, uint32, uint64) or `real_type`; a 1 x n array
  //! becomes a vector (`vec_bool_type`, `vec_int_type`, ...), any other 2-D
  //! numeric array a matrix. A logical scalar becomes `bool_type`, a logical
  //! vector (1 x n or n x 1) a `vec_bool_type`; since there is no boolean
  //! matrix type, a logical matrix becomes a generic vector with one
  //! `vec_bool_type` per row (it is exported as an n_rows x 1 cell array of
  //! logical column vectors). Complex arrays become `complex_type` containers (the
  //! integer ones are converted to double). A char array with one row becomes a
  //! string, with several rows a `vec_string_type` (one string per row, padding
  //! kept). A cell array becomes a generic vector, a struct a map (a struct
  //! array becomes a vector of the field values, element by element).
  //!
  //! \param[in]  mx `mxArray` to convert.
  //! \param[out] gc Container receiving the converted data.
  //!
  void mxArray_to_GenericContainer( mxArray const * mx, GenericContainer & gc );

  //!
  //! Convert an `mxArray` containing a sparse matrix to a `GenericContainer`.
  //! The `GenericContainer` will constain a map with the sparse matrix in
  //! compressed column format (https://en.wikipedia.org/wiki/Sparse_matrix)
  //!
  //! - "jc" pointer to the columns
  //! - "ir" index of the rows
  //! - "values" vector of real (or complex) numbers with nonzeros of the matrix
  //!   (a logical sparse matrix is stored with values 1.0)
  //! - "nrows", "ncols" number of rows and columns of the matrix
  //!
  //! \param[in]  mx Sparse `mxArray` to convert.
  //! \param[out] gc Container receiving the map.
  //!
  void mxSparse_to_GenericContainer( mxArray const * mx, GenericContainer & gc );

  //!
  //! Convert `GenericContainer` to an `mxArray`.
  //!
  //! Every vector is written as a COLUMN vector (n x 1), matrices column-major.
  //! The integer classes follow the type: `int_type` (scalars, vectors,
  //! matrices) becomes `int32`, `long_type` becomes `int64`; `bool_type`
  //! vectors become `logical`, string vectors and generic vectors n x 1 cell
  //! arrays, a map a 1 x 1 struct. A map key that
  //! is not a valid MATLAB field name is changed like
  //! `matlab.lang.makeValidName` does (invalid characters become '_', an 'x' is
  //! prefixed if the first one is not a letter, at most 63 characters, unique).
  //! Throws `std::runtime_error` if a stored value cannot be read as its type.
  //!
  //! \param[in]  gc Container to convert.
  //! \param[out] mx Newly created `mxArray`.
  //!
  void GenericContainer_to_mxArray( GenericContainer const & gc, mxArray *& mx );

  //!
  //! Print the contents of `GenericContainer` to the `MATLAB` console
  //!
  //! \param[in] gc Container to print.
  //!
  void mexPrint( GenericContainer const & gc );

  // ===========================================================================

  //!
  //! Convert a boolean to a `mxArray`
  //!
  //! \param[in]  val Value to convert.
  //! \param[out] mx  Newly created `mxArray`.
  //!
  void to_mxArray( bool const & val, mxArray *& mx );

  //!
  //! Convert an integer to a `mxArray` (`int32` scalar)
  //!
  //! \param[in]  val Value to convert.
  //! \param[out] mx  Newly created `mxArray`.
  //!
  void to_mxArray( int_type const & val, mxArray *& mx );

  //!
  //! Convert a long integer to a `mxArray` (`int64` scalar)
  //!
  //! \param[in]  val Value to convert.
  //! \param[out] mx  Newly created `mxArray`.
  //!
  void to_mxArray( long_type const & val, mxArray *& mx );

  //!
  //! Convert a real number to a `mxArray`
  //!
  //! \param[in]  val Value to convert.
  //! \param[out] mx  Newly created `mxArray`.
  //!
  void to_mxArray( real_type const & val, mxArray *& mx );

  //!
  //! Convert a complex number to a `mxArray`
  //!
  //! \param[in]  val Value to convert.
  //! \param[out] mx  Newly created `mxArray`.
  //!
  void to_mxArray( complex_type const & val, mxArray *& mx );

  //!
  //! Convert a C string to a `mxArray` (without this overload a string
  //! literal would select the `bool` one)
  //!
  //! \param[in]  val Value to convert.
  //! \param[out] mx  Newly created `mxArray`.
  //!
  void to_mxArray( char const * val, mxArray *& mx );

  //!
  //! Convert a string to a `mxArray`
  //!
  //! \param[in]  val Value to convert.
  //! \param[out] mx  Newly created `mxArray`.
  //!
  void to_mxArray( string_view val, mxArray *& mx );

  //!
  //! Convert a vector of boolean to a `mxArray` (`logical` column, n x 1)
  //!
  //! \param[in]  val Value to convert.
  //! \param[out] mx  Newly created `mxArray`.
  //!
  void to_mxArray( vec_bool_type const & val, mxArray *& mx );

  //!
  //! Convert a vector of integer to a `mxArray` (`int32` column, n x 1)
  //!
  //! \param[in]  val Value to convert.
  //! \param[out] mx  Newly created `mxArray`.
  //!
  void to_mxArray( vec_int_type const & val, mxArray *& mx );

  //!
  //! Convert a vector of long integer to a `mxArray` (`int64` column, n x 1)
  //!
  //! \param[in]  val Value to convert.
  //! \param[out] mx  Newly created `mxArray`.
  //!
  void to_mxArray( vec_long_type const & val, mxArray *& mx );

  //!
  //! Convert a vector of real number to a `mxArray` (column, n x 1)
  //!
  //! \param[in]  val Value to convert.
  //! \param[out] mx  Newly created `mxArray`.
  //!
  void to_mxArray( vec_real_type const & val, mxArray *& mx );

  //!
  //! Convert a vector of complex number to a `mxArray` (column, n x 1)
  //!
  //! \param[in]  val Value to convert.
  //! \param[out] mx  Newly created `mxArray`.
  //!
  void to_mxArray( vec_complex_type const & val, mxArray *& mx );

  //!
  //! Convert a vector of string to a `mxArray`.
  //! The data will be an n x 1 cell array.
  //!
  //! \param[in]  val Value to convert.
  //! \param[out] mx  Newly created `mxArray`.
  //!
  void to_mxArray( vec_string_type const & val, mxArray *& mx );

  //!
  //! Convert a matrix of integer to a `mxArray` (`int32`)
  //!
  //! \param[in]  val Value to convert.
  //! \param[out] mx  Newly created `mxArray`.
  //!
  void to_mxArray( mat_int_type const & val, mxArray *& mx );

  //!
  //! Convert a matrix of long integer to a `mxArray` (`int64`)
  //!
  //! \param[in]  val Value to convert.
  //! \param[out] mx  Newly created `mxArray`.
  //!
  void to_mxArray( mat_long_type const & val, mxArray *& mx );

  //!
  //! Convert a matrix of real number to a `mxArray`
  //!
  //! \param[in]  val Value to convert.
  //! \param[out] mx  Newly created `mxArray`.
  //!
  void to_mxArray( mat_real_type const & val, mxArray *& mx );

  //!
  //! Convert a matrix of complex number to a `mxArray`
  //!
  //! \param[in]  val Value to convert.
  //! \param[out] mx  Newly created `mxArray`.
  //!
  void to_mxArray( mat_complex_type const & val, mxArray *& mx );

}  // namespace GC_namespace

#endif
