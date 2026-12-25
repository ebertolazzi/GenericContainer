/****************************************************************************\
  Copyright (c) Enrico Bertolazzi 2014
  See file license.txt
\****************************************************************************/

#include "GenericContainer/GenericContainerInterface_matlab.hh"

#include <iostream>
#include <cstdint>
#include <limits>
#include <set>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <vector>

#ifndef DOXYGEN_SHOULD_SKIP_THIS
using namespace std;
#endif

namespace GC_namespace
{

  // ===========================================================================
  void mexPrint( GenericContainer const & gc )
  {
    std::ostringstream ss;
    gc.print( ss );
    mexPrintf( "%s\n", ss.str().data() );
  }

  // ===========================================================================
  //
  // Errors are reported by throwing std::runtime_error (GC_assert).  The mex
  // gateways in this directory catch them and raise a MATLAB error with
  // mexErrMsgIdAndTxt; any other caller must do the same, because a C++
  // exception must not escape from mexFunction.
  //

  // N-D (> 2) numeric arrays cannot be represented by vectors/matrices.
  static void mx_check_2d( mxArray const * mx )
  {
    GC_assert(
      mxGetNumberOfDimensions( mx ) == 2,
      "mxArray_to_GenericContainer: {}-D arrays of class {} are not supported (only scalars, vectors and matrices)",
      static_cast<unsigned>( mxGetNumberOfDimensions( mx ) ),
      mxGetClassName( mx )
    );
  }

  static void mx_to_vec_bool( mxArray const * mx, GenericContainer & gc )
  {
    if ( mxGetNumberOfElements( mx ) == 1 ) { gc = mxIsLogicalScalarTrue( mx ); }
    else
    {
      mx_check_2d( mx );
      mxLogical const * pr{ mxGetLogicals( mx ) };
      std::size_t const nr{ mxGetM( mx ) };
      std::size_t const nc{ mxGetN( mx ) };
      if ( nr <= 1 || nc <= 1 )
      {
        // a logical vector (1 x n or n x 1) becomes a vec_bool_type
        vec_bool_type & vec{ gc.set_vec_bool( nr * nc ) };
        for ( std::size_t idx{ 0 }; idx < nr * nc; ++idx ) vec[idx] = pr[idx] != 0;
      }
      else
      {
        // there is no boolean matrix type: a logical matrix becomes a generic
        // vector with one vec_bool_type per row
        gc.set_vector( nr );
        for ( std::size_t i{ 0 }; i < nr; ++i )
        {
          vec_bool_type & row{ gc[i].set_vec_bool( nc ) };
          for ( std::size_t j{ 0 }; j < nc; ++j ) row[j] = pr[i + j * nr] != 0;
        }
      }
    }
  }

  template <typename T> static void mx_to_vec_int( mxArray const * mx, GenericContainer & gc )
  {
    T const * pr{ static_cast<T const *>( mxGetData( mx ) ) };
    if ( mxGetNumberOfElements( mx ) == 1 ) { gc.set_int( int_type( *pr ) ); }
    else
    {
      mx_check_2d( mx );
      mwSize const * dims{ mxGetDimensions( mx ) };
      unsigned       total_num_of_elements{ static_cast<unsigned>( mxGetNumberOfElements( mx ) ) };
      unsigned       nx{ static_cast<unsigned>( dims[0] ) };
      unsigned       ny{ static_cast<unsigned>( dims[1] ) };
      if ( nx == 1 )
      {
        vec_int_type & vec = gc.set_vec_int( total_num_of_elements );
        for ( unsigned idx{ 0 }; idx < total_num_of_elements; ++idx ) vec[idx] = int_type( *pr++ );
      }
      else
      {
        mat_int_type & mat{ gc.set_mat_int( nx, ny ) };
        for ( unsigned j{ 0 }; j < ny; ++j )
          for ( unsigned i{ 0 }; i < nx; ++i ) mat( i, j ) = int_type( *pr++ );
      }
    }
  }

  // uint64 values above INT64_MAX do not fit in long_type: it is an error.
  template <typename T> static long_type mx_to_long_checked( T v )
  {
    if constexpr ( std::is_unsigned_v<T> && sizeof( T ) >= sizeof( long_type ) )
    {
      GC_assert(
        v <= static_cast<T>( std::numeric_limits<long_type>::max() ),
        "mxArray_to_GenericContainer: uint64 value {} does not fit in a signed 64-bit integer",
        static_cast<unsigned long long>( v )
      );
    }
    return static_cast<long_type>( v );
  }

  template <typename T> static void mx_to_vec_long( mxArray const * mx, GenericContainer & gc )
  {
    T const * pr{ static_cast<T const *>( mxGetData( mx ) ) };
    if ( mxGetNumberOfElements( mx ) == 1 ) { gc.set_long( mx_to_long_checked( *pr ) ); }
    else
    {
      mx_check_2d( mx );
      mwSize const * dims{ mxGetDimensions( mx ) };
      unsigned       total_num_of_elements{ static_cast<unsigned>( mxGetNumberOfElements( mx ) ) };
      unsigned       nx{ static_cast<unsigned>( dims[0] ) };
      unsigned       ny{ static_cast<unsigned>( dims[1] ) };
      if ( nx == 1 )
      {
        vec_long_type & vec{ gc.set_vec_long( total_num_of_elements ) };
        for ( unsigned idx{ 0 }; idx < total_num_of_elements; ++idx ) vec[idx] = mx_to_long_checked( *pr++ );
      }
      else
      {
        mat_long_type & mat{ gc.set_mat_long( nx, ny ) };
        for ( unsigned j{ 0 }; j < ny; ++j )
          for ( unsigned i{ 0 }; i < nx; ++i ) mat( i, j ) = mx_to_long_checked( *pr++ );
      }
    }
  }

  // ===========================================================================

  template <typename T> static void mx_to_vec_real( mxArray const * mx, GenericContainer & gc )
  {
    T const * pr{ static_cast<T const *>( mxGetData( mx ) ) };
    if ( mxGetNumberOfElements( mx ) == 1 ) { gc = real_type( *pr ); }
    else
    {
      mx_check_2d( mx );
      mwSize const * dims{ mxGetDimensions( mx ) };
      unsigned       total_num_of_elements{ static_cast<unsigned>( mxGetNumberOfElements( mx ) ) };
      unsigned       nx{ static_cast<unsigned>( dims[0] ) };
      unsigned       ny{ static_cast<unsigned>( dims[1] ) };
      if ( nx == 1 )
      {
        vec_real_type & vec{ gc.set_vec_real( total_num_of_elements ) };
        for ( unsigned idx{ 0 }; idx < total_num_of_elements; ++idx ) vec[idx] = real_type( *pr++ );
      }
      else
      {
        mat_real_type & mat = gc.set_mat_real( nx, ny );
        for ( unsigned idx{ 0 }; idx < total_num_of_elements; ++idx ) mat[idx] = real_type( *pr++ );
      }
    }
  }

  // ===========================================================================

#if MX_HAS_INTERLEAVED_COMPLEX

  // typed accessors of the interleaved complex data: the element type of the
  // array depends on the class ID (mxComplexDouble, mxComplexSingle,
  // mxComplexInt8, ...), reading it as mxComplexDouble is out of bounds.
  static mxComplexDouble const * mx_cdata( mxArray const * mx, double ) { return mxGetComplexDoubles( mx ); }
  static mxComplexSingle const * mx_cdata( mxArray const * mx, float ) { return mxGetComplexSingles( mx ); }
  static mxComplexInt8 const *   mx_cdata( mxArray const * mx, int8_t ) { return mxGetComplexInt8s( mx ); }
  static mxComplexUint8 const *  mx_cdata( mxArray const * mx, uint8_t ) { return mxGetComplexUint8s( mx ); }
  static mxComplexInt16 const *  mx_cdata( mxArray const * mx, int16_t ) { return mxGetComplexInt16s( mx ); }
  static mxComplexUint16 const * mx_cdata( mxArray const * mx, uint16_t ) { return mxGetComplexUint16s( mx ); }
  static mxComplexInt32 const *  mx_cdata( mxArray const * mx, int32_t ) { return mxGetComplexInt32s( mx ); }
  static mxComplexUint32 const * mx_cdata( mxArray const * mx, uint32_t ) { return mxGetComplexUint32s( mx ); }
  static mxComplexInt64 const *  mx_cdata( mxArray const * mx, int64_t ) { return mxGetComplexInt64s( mx ); }
  static mxComplexUint64 const * mx_cdata( mxArray const * mx, uint64_t ) { return mxGetComplexUint64s( mx ); }

#endif

  // complex integers are stored as (double) complex numbers, values of
  // 64-bit integers above 2^53 are rounded.
  template <typename T> static void mx_to_vec_complex( mxArray const * mx, GenericContainer & gc )
  {
#if MX_HAS_INTERLEAVED_COMPLEX
    auto const * data{ mx_cdata( mx, T{} ) };
    auto         elem = [data]( std::size_t i ) -> complex_type
    { return complex_type( real_type( data[i].real ), real_type( data[i].imag ) ); };
#else
    T const * pr{ static_cast<T const *>( mxGetData( mx ) ) };
    T const * pi{ static_cast<T const *>( mxGetImagData( mx ) ) };
    auto      elem = [pr, pi]( std::size_t i ) -> complex_type
    { return complex_type( real_type( pr[i] ), real_type( pi[i] ) ); };
#endif

    if ( mxGetNumberOfElements( mx ) == 1 ) { gc = elem( 0 ); }
    else
    {
      mx_check_2d( mx );
      mwSize const * dims{ mxGetDimensions( mx ) };
      unsigned       total_num_of_elements{ static_cast<unsigned>( mxGetNumberOfElements( mx ) ) };
      unsigned       nx{ static_cast<unsigned>( dims[0] ) };
      unsigned       ny{ static_cast<unsigned>( dims[1] ) };
      if ( nx == 1 )
      {
        vec_complex_type & vec{ gc.set_vec_complex( total_num_of_elements ) };
        for ( unsigned idx{ 0 }; idx < total_num_of_elements; ++idx ) vec[idx] = elem( idx );
      }
      else
      {
        mat_complex_type & mat{ gc.set_mat_complex( nx, ny ) };
        for ( unsigned idx{ 0 }; idx < total_num_of_elements; ++idx ) mat[idx] = elem( idx );
      }
    }
  }

  // ===========================================================================

  // Append the code point `cp` to `out` encoded as UTF-8.
  static void append_utf8( std::string & out, char32_t cp )
  {
    if ( cp < 0x80 ) { out.push_back( static_cast<char>( cp ) ); }
    else if ( cp < 0x800 )
    {
      out.push_back( static_cast<char>( 0xC0 | ( cp >> 6 ) ) );
      out.push_back( static_cast<char>( 0x80 | ( cp & 0x3F ) ) );
    }
    else if ( cp < 0x10000 )
    {
      out.push_back( static_cast<char>( 0xE0 | ( cp >> 12 ) ) );
      out.push_back( static_cast<char>( 0x80 | ( ( cp >> 6 ) & 0x3F ) ) );
      out.push_back( static_cast<char>( 0x80 | ( cp & 0x3F ) ) );
    }
    else
    {
      out.push_back( static_cast<char>( 0xF0 | ( cp >> 18 ) ) );
      out.push_back( static_cast<char>( 0x80 | ( ( cp >> 12 ) & 0x3F ) ) );
      out.push_back( static_cast<char>( 0x80 | ( ( cp >> 6 ) & 0x3F ) ) );
      out.push_back( static_cast<char>( 0x80 | ( cp & 0x3F ) ) );
    }
  }

  // Row `i` of a char matrix (column-major UTF-16 code units) as a UTF-8 string;
  // surrogate pairs are combined, an unpaired surrogate becomes U+FFFD.
  static std::string mx_char_row_to_utf8( mxChar const * chars, std::size_t rows, std::size_t cols, std::size_t i )
  {
    std::string out;
    out.reserve( cols );
    for ( std::size_t j{ 0 }; j < cols; ++j )
    {
      char32_t cu{ static_cast<char16_t>( chars[i + j * rows] ) };
      if ( cu >= 0xD800 && cu <= 0xDBFF )
      {
        char32_t lo{ j + 1 < cols ? static_cast<char32_t>( static_cast<char16_t>( chars[i + ( j + 1 ) * rows] ) ) : 0 };
        if ( lo >= 0xDC00 && lo <= 0xDFFF )
        {
          cu = 0x10000 + ( ( cu - 0xD800 ) << 10 ) + ( lo - 0xDC00 );
          ++j;
        }
        else
          cu = 0xFFFD;
      }
      else if ( cu >= 0xDC00 && cu <= 0xDFFF )
        cu = 0xFFFD;
      append_utf8( out, cu );
    }
    return out;
  }

  // A char array with at most one row becomes a string; a char matrix with
  // several rows becomes a vec_string_type, one string per row (the padding of
  // the rows is kept). Both are UTF-8 encoded (the strings of the library are
  // UTF-8; mxArrayToString would truncate to the system encoding and would read
  // a matrix in column-major order).
  static void mx_char_to_gc( mxArray const * mx, GenericContainer & gc )
  {
    GC_assert(
      mxGetNumberOfDimensions( mx ) == 2,
      "mxArray_to_GenericContainer: {}-D char arrays are not supported",
      static_cast<unsigned>( mxGetNumberOfDimensions( mx ) )
    );
    std::size_t const rows{ mxGetM( mx ) };
    if ( rows <= 1 )
    {
      char * s{ mxArrayToUTF8String( mx ) };
      GC_assert( s != nullptr, "mxArray_to_GenericContainer: cannot convert char array to string" );
      std::string tmp;
      try
      {
        tmp = s;
      }
      catch ( ... )
      {
        mxFree( s );
        throw;
      }
      mxFree( s );
      gc = tmp;
    }
    else
    {
      std::size_t const cols{ mxGetN( mx ) };
      mxChar const *    chars{ mxGetChars( mx ) };
      vec_string_type & vec{ gc.set_vec_string( rows ) };
      for ( std::size_t i{ 0 }; i < rows; ++i ) vec[i] = mx_char_row_to_utf8( chars, rows, cols, i );
    }
  }

  static void mx_to_vector( mxArray const * mx, GenericContainer & gc )
  {
    unsigned ne{ static_cast<unsigned>( mxGetNumberOfElements( mx ) ) };
    gc.set_vector( ne );
    for ( unsigned idx{ 0 }; idx < ne; ++idx )
    {
      GenericContainer & gc1  = gc[idx];
      mxArray const *    cell = mxGetCell( mx, idx );
      mxArray_to_GenericContainer( cell, gc1 );
    }
  }

  // ===========================================================================

  static void mx_to_map( mxArray const * mx, GenericContainer & gc )
  {
    gc.set_map();
    int numFields{ static_cast<int>( mxGetNumberOfFields( mx ) ) };
    for ( int ifield{ 0 }; ifield < numFields; ++ifield )
    {
      char const *       field_name{ static_cast<char const *>( mxGetFieldNameByNumber( mx, ifield ) ) };
      GenericContainer & gc1 = gc[field_name];
      unsigned           nr{ static_cast<unsigned>( mxGetM( mx ) ) };
      unsigned           nc{ static_cast<unsigned>( mxGetN( mx ) ) };
      if ( nc == 1 && nr == 1 )
      {
        mxArray const * mxField = mxGetFieldByNumber( mx, 0, ifield );
        mxArray_to_GenericContainer( mxField, gc1 );
      }
      else
      {
        gc1.set_vector( nr * nc );
        for ( unsigned i{ 0 }; i < nr * nc; ++i )
        {
          mxArray const * mxField{ mxGetFieldByNumber( mx, i, ifield ) };
          mxArray_to_GenericContainer( mxField, gc1[i] );
        }
      }
    }
  }

  // ===========================================================================

  void mxSparse_to_GenericContainer( mxArray const * mx, GenericContainer & gc )
  {
    mwIndex const * irs   = mxGetIr( mx );
    mwIndex const * jcs   = mxGetJc( mx );
    size_t const    nrows = mxGetM( mx );
    size_t const    nc    = mxGetN( mx );
    mwIndex const   nnz   = jcs[nc];

    constexpr size_t imax{ static_cast<size_t>( std::numeric_limits<int_type>::max() ) };
    GC_assert( nrows <= imax && nc < imax, "mxSparse_to_GenericContainer: matrix size overflow" );
    GC_assert( nnz <= static_cast<mwIndex>( imax ), "mxSparse_to_GenericContainer: number of nonzeros overflow" );

    // the sizes are needed because trailing empty rows/columns are
    // not recoverable from jc and ir
    gc.set_map();
    gc["nrows"].set_int( static_cast<int_type>( nrows ) );
    gc["ncols"].set_int( static_cast<int_type>( nc ) );

    vec_int_type & jc = gc["jc"].set_vec_int( nc + 1 );
    vec_int_type & ir = gc["ir"].set_vec_int( nnz );

    for ( size_t i{ 0 }; i <= nc; ++i ) jc[i] = static_cast<int_type>( jcs[i] );
    for ( mwIndex i{ 0 }; i < nnz; ++i ) ir[i] = static_cast<int_type>( irs[i] );

    if ( mxIsComplex( mx ) )
    {
      vec_complex_type & val = gc["values"].set_vec_complex( nnz );
#if MX_HAS_INTERLEAVED_COMPLEX
      mxComplexDouble const * data = mxGetComplexDoubles( mx );
      for ( mwIndex i{ 0 }; i < nnz; ++i ) val[i] = complex_type( data[i].real, data[i].imag );
#else
      real_type const * sr = mxGetPr( mx );
      real_type const * si = mxGetPi( mx );
      for ( mwIndex i{ 0 }; i < nnz; ++i ) val[i] = complex_type( sr[i], si[i] );
#endif
    }
    else if ( mxIsLogical( mx ) )
    {
      // logical sparse matrix: values are 1-byte mxLogical, stored as 1.0
      mxLogical const * sl  = mxGetLogicals( mx );
      vec_real_type &   val = gc["values"].set_vec_real( nnz );
      for ( mwIndex i{ 0 }; i < nnz; ++i ) val[i] = sl[i] ? 1.0 : 0.0;
    }
    else
    {
      real_type const * sr  = mxGetPr( mx );
      vec_real_type &   val = gc["values"].set_vec_real( nnz );
      for ( mwIndex i{ 0 }; i < nnz; ++i ) val[i] = sr[i];
    }
  }

  // ===========================================================================

  void mxArray_to_GenericContainer( mxArray const * mx, GenericContainer & gc )
  {
    gc.clear();
    if ( mx == nullptr ) return;
    mxClassID category = mxGetClassID( mx );
    if ( category == mxCELL_CLASS ) { mx_to_vector( mx, gc ); }
    else if ( category == mxSTRUCT_CLASS ) { mx_to_map( mx, gc ); }
    else if ( category == mxCHAR_CLASS ) { mx_char_to_gc( mx, gc ); }
    else if ( mxIsSparse( mx ) ) { mxSparse_to_GenericContainer( mx, gc ); }
    else if ( mxIsClass( mx, "string" ) )
    {
      // https://it.mathworks.com/matlabcentral/answers/330929-how-to-access-matlab-string-data-in-mex-c
      // Matlab's String class is encapsulated,
      // use Matlab call to convert it to char array
      mxArray * string_class[1] = { const_cast<mxArray *>( mx ) };
      mxArray * char_array[1]   = { nullptr };
      // mexCallMATLAB would abort the MEX file on error: trap the MException instead
      mxArray * ME{ mexCallMATLABWithTrap( 1, char_array, 1, string_class, "char" ) };
      if ( ME != nullptr )
      {
        mxDestroyArray( ME );
        throw std::runtime_error( "mxArray_to_GenericContainer: cannot convert a string object to char (MATLAB error)" );
      }
      GC_assert( char_array[0] != nullptr, "mxArray_to_GenericContainer: cannot convert a string object to char" );
      try
      {
        mx_char_to_gc( char_array[0], gc );
      }
      catch ( ... )
      {
        mxDestroyArray( char_array[0] );
        throw;
      }
      mxDestroyArray( char_array[0] );
    }
    else
    {
      if ( mxIsComplex( mx ) )
      {
        switch ( category )
        {
          case mxINT8_CLASS: mx_to_vec_complex<int8_t>( mx, gc ); break;
          case mxUINT8_CLASS: mx_to_vec_complex<uint8_t>( mx, gc ); break;
          case mxINT16_CLASS: mx_to_vec_complex<int16_t>( mx, gc ); break;
          case mxUINT16_CLASS: mx_to_vec_complex<uint16_t>( mx, gc ); break;
          case mxINT32_CLASS: mx_to_vec_complex<int32_t>( mx, gc ); break;
          case mxUINT32_CLASS: mx_to_vec_complex<uint32_t>( mx, gc ); break;
          case mxINT64_CLASS: mx_to_vec_complex<int64_t>( mx, gc ); break;
          case mxUINT64_CLASS: mx_to_vec_complex<uint64_t>( mx, gc ); break;
          case mxSINGLE_CLASS: mx_to_vec_complex<float>( mx, gc ); break;
          case mxDOUBLE_CLASS: mx_to_vec_complex<double>( mx, gc ); break;
          default: GC_assert( false, "mxArray_to_GenericContainer: complex class {} not converted", mxGetClassName( mx ) );
        }
      }
      else
      {
        switch ( category )
        {
          case mxLOGICAL_CLASS: mx_to_vec_bool( mx, gc ); break;
          case mxINT8_CLASS: mx_to_vec_int<int8_t>( mx, gc ); break;
          case mxUINT8_CLASS: mx_to_vec_int<uint8_t>( mx, gc ); break;
          case mxINT16_CLASS: mx_to_vec_int<int16_t>( mx, gc ); break;
          case mxUINT16_CLASS: mx_to_vec_int<uint16_t>( mx, gc ); break;
          case mxINT32_CLASS: mx_to_vec_int<int32_t>( mx, gc ); break;
          case mxUINT32_CLASS: mx_to_vec_long<uint32_t>( mx, gc ); break;  // does not fit in int_type
          case mxINT64_CLASS: mx_to_vec_long<int64_t>( mx, gc ); break;
          case mxUINT64_CLASS: mx_to_vec_long<uint64_t>( mx, gc ); break;  // range checked
          case mxSINGLE_CLASS: mx_to_vec_real<float>( mx, gc ); break;
          case mxDOUBLE_CLASS: mx_to_vec_real<double>( mx, gc ); break;
          default: GC_assert( false, "mxArray_to_GenericContainer: class {} not converted", mxGetClassName( mx ) );
        }
      }
    }
  }

  // ===========================================================================

  void to_mxArray( bool const & val_in, mxArray *& mx )
  {
    mxLogical val = val_in ? 1 : 0;
    mx            = mxCreateLogicalScalar( val );
  }

  void to_mxArray( int_type const & val, mxArray *& mx )
  {
    mwSize dims[2]                             = { 1, 1 };
    mx                                         = mxCreateNumericArray( 2, dims, mxINT32_CLASS, mxREAL );
    *static_cast<int32_t *>( mxGetData( mx ) ) = static_cast<int32_t>( val );
  }

  void to_mxArray( long_type const & val, mxArray *& mx )
  {
    mwSize dims[2]                             = { 1, 1 };
    mx                                         = mxCreateNumericArray( 2, dims, mxINT64_CLASS, mxREAL );
    *static_cast<int64_t *>( mxGetData( mx ) ) = int64_t( val );
  }

  void to_mxArray( real_type const & val, mxArray *& mx )
  { mx = mxCreateDoubleScalar( val ); }

  void to_mxArray( complex_type const & val, mxArray *& mx )
  {
    mwSize dims[2] = { 1, 1 };
    mx             = mxCreateNumericArray( 2, dims, mxDOUBLE_CLASS, mxCOMPLEX );

#if MX_HAS_INTERLEAVED_COMPLEX
    mxComplexDouble * data = reinterpret_cast<mxComplexDouble *>( mxGetData( mx ) );
    data[0].real           = val.real();
    data[0].imag           = val.imag();
#else
    *mxGetPr( mx ) = val.real();
    *mxGetPi( mx ) = val.imag();
#endif
  }

  void to_mxArray( char const * val, mxArray *& mx )
  { mx = mxCreateString( val != nullptr ? val : "" ); }

  void to_mxArray( string_view val, mxArray *& mx )
  {
    // the view may not be NUL terminated: copy it
    std::string const tmp( val );
    mx = mxCreateString( tmp.c_str() );
  }

  // Vectors are exported as COLUMN vectors (n x 1), whatever the element type.

  void to_mxArray( vec_bool_type const & val, mxArray *& mx )
  {
    mwSize dims[2]  = { mwSize( val.size() ), 1 };
    mx              = mxCreateNumericArray( 2, dims, mxLOGICAL_CLASS, mxREAL );
    mxLogical * ptr = static_cast<mxLogical *>( mxGetData( mx ) );
    for ( mwSize i = 0; i < dims[0]; ++i ) ptr[i] = val[i];
  }

  void to_mxArray( vec_int_type const & val, mxArray *& mx )
  {
    mwSize dims[2] = { mwSize( val.size() ), 1 };
    mx             = mxCreateNumericArray( 2, dims, mxINT32_CLASS, mxREAL );
    int32_t * ptr  = static_cast<int32_t *>( mxGetData( mx ) );
    for ( mwSize i = 0; i < dims[0]; ++i ) ptr[i] = int32_t( val[i] );
  }

  void to_mxArray( vec_long_type const & val, mxArray *& mx )
  {
    mwSize dims[2] = { mwSize( val.size() ), 1 };
    mx             = mxCreateNumericArray( 2, dims, mxINT64_CLASS, mxREAL );
    int64_t * ptr  = static_cast<int64_t *>( mxGetData( mx ) );
    for ( mwSize i = 0; i < dims[0]; ++i ) ptr[i] = int64_t( val[i] );
  }

  void to_mxArray( vec_real_type const & val, mxArray *& mx )
  {
    mwSize dims[2]  = { mwSize( val.size() ), 1 };
    mx              = mxCreateNumericArray( 2, dims, mxDOUBLE_CLASS, mxREAL );
    real_type * ptr = mxGetPr( mx );
    for ( mwSize i = 0; i < dims[0]; ++i ) ptr[i] = val[i];
  }


  void to_mxArray( vec_complex_type const & val, mxArray *& mx )
  {
    mwSize dims[2] = { mwSize( val.size() ), 1 };
    mx             = mxCreateNumericArray( 2, dims, mxDOUBLE_CLASS, mxCOMPLEX );

#if MX_HAS_INTERLEAVED_COMPLEX
    mxComplexDouble * data = reinterpret_cast<mxComplexDouble *>( mxGetData( mx ) );
    for ( mwSize i = 0; i < dims[0]; ++i )
    {
      data[i].real = val[i].real();
      data[i].imag = val[i].imag();
    }
#else
    real_type * ptr = mxGetPr( mx );
    real_type * pti = mxGetPi( mx );
    for ( mwSize i = 0; i < dims[0]; ++i )
    {
      ptr[i] = val[i].real();
      pti[i] = val[i].imag();
    }
#endif
  }

  void to_mxArray( vec_string_type const & val, mxArray *& mx )
  {
    mwSize dims[2] = { mwSize( val.size() ), 1 };
    mx             = mxCreateCellMatrix( dims[0], dims[1] );
    for ( mwSize i = 0; i < dims[0]; ++i ) mxSetCell( mx, i, mxCreateString( val[i].c_str() ) );
  }

  void to_mxArray( mat_int_type const & val, mxArray *& mx )
  {
    mwSize const nr = static_cast<mwSize>( val.num_rows() );
    mwSize const nc = static_cast<mwSize>( val.num_cols() );
    mwSize      dims[2] = { nr, nc };
    mx                  = mxCreateNumericArray( 2, dims, mxINT32_CLASS, mxREAL );
    int32_t * ptr       = static_cast<int32_t *>( mxGetData( mx ) );
    mwSize    k         = 0;
    for ( mwSize j{ 0 }; j < nc; ++j )
      for ( mwSize i{ 0 }; i < nr; ++i ) ptr[k++] = val( i, j );
  }

  void to_mxArray( mat_long_type const & val, mxArray *& mx )
  {
    mwSize const nr = static_cast<mwSize>( val.num_rows() );
    mwSize const nc = static_cast<mwSize>( val.num_cols() );
    mwSize      dims[2] = { nr, nc };
    mx                  = mxCreateNumericArray( 2, dims, mxINT64_CLASS, mxREAL );
    int64_t * ptr       = static_cast<int64_t *>( mxGetData( mx ) );
    mwSize    k         = 0;
    for ( mwSize j{ 0 }; j < nc; ++j )
      for ( mwSize i{ 0 }; i < nr; ++i ) ptr[k++] = val( i, j );
  }

  void to_mxArray( mat_real_type const & val, mxArray *& mx )
  {
    mwSize const nr = static_cast<mwSize>( val.num_rows() );
    mwSize const nc = static_cast<mwSize>( val.num_cols() );
    mwSize      dims[2] = { nr, nc };
    mx                  = mxCreateNumericArray( 2, dims, mxDOUBLE_CLASS, mxREAL );
    real_type * ptr     = mxGetPr( mx );
    mwSize      k       = 0;
    for ( mwSize j{ 0 }; j < nc; ++j )
      for ( mwSize i{ 0 }; i < nr; ++i ) ptr[k++] = val( i, j );
  }

  void to_mxArray( mat_complex_type const & val, mxArray *& mx )
  {
    mwSize const nr = static_cast<mwSize>( val.num_rows() );
    mwSize const nc = static_cast<mwSize>( val.num_cols() );
    mwSize      dims[2] = { nr, nc };
    mx                  = mxCreateNumericArray( 2, dims, mxDOUBLE_CLASS, mxCOMPLEX );

#if MX_HAS_INTERLEAVED_COMPLEX
    mxComplexDouble * data = reinterpret_cast<mxComplexDouble *>( mxGetData( mx ) );
    mwSize            k    = 0;
    for ( mwSize j{ 0 }; j < nc; ++j )
    {
      for ( mwSize i{ 0 }; i < nr; ++i )
      {
        complex_type const & vij{ val( i, j ) };
        data[k].real = vij.real();
        data[k].imag = vij.imag();
        ++k;
      }
    }
#else
    real_type * ptr = mxGetPr( mx );
    real_type * pti = mxGetPi( mx );
    mwSize      k   = 0;
    for ( mwSize j{ 0 }; j < nc; ++j )
    {
      for ( mwSize i{ 0 }; i < nr; ++i )
      {
        complex_type const & vij{ val( i, j ) };
        ptr[k] = vij.real();
        pti[k] = vij.imag();
        ++k;
      }
    }
#endif
  }

  // ===========================================================================

  // Turn the map keys into valid MATLAB field names (what
  // matlab.lang.makeValidName does, without its capitalization rules): a name
  // that is already valid is kept; otherwise invalid characters become '_', an
  // 'x' is prefixed if the first character is not a letter, the name is cut to
  // namelengthmax (63) and made unique with a numeric suffix.
  static void mx_make_valid_field_names( std::vector<std::string> & names )
  {
    constexpr std::size_t max_len{ 63 };  // namelengthmax
    auto is_alpha = []( char c ) { return ( c >= 'a' && c <= 'z' ) || ( c >= 'A' && c <= 'Z' ); };
    auto is_valid_char = [&]( char c ) { return is_alpha( c ) || ( c >= '0' && c <= '9' ) || c == '_'; };
    auto is_valid_name = [&]( std::string const & n )
    {
      if ( n.empty() || n.size() > max_len || !is_alpha( n[0] ) ) return false;
      for ( char c : n )
        if ( !is_valid_char( c ) ) return false;
      return true;
    };

    // valid names are kept as they are and reserved first
    std::set<std::string> used;
    for ( auto const & n : names )
      if ( is_valid_name( n ) ) used.insert( n );

    for ( auto & n : names )
    {
      if ( is_valid_name( n ) ) continue;
      std::string v;
      v.reserve( n.size() + 1 );
      for ( char c : n ) v.push_back( is_valid_char( c ) ? c : '_' );
      if ( v.empty() || !is_alpha( v[0] ) ) v.insert( v.begin(), 'x' );
      if ( v.size() > max_len ) v.resize( max_len );
      std::string cand{ v };
      for ( unsigned k{ 1 }; used.count( cand ) > 0; ++k )
      {
        std::string const suffix{ std::to_string( k ) };
        cand = v.substr( 0, max_len - suffix.size() ) + suffix;
      }
      used.insert( cand );
      n = cand;
    }
  }

  void GenericContainer_to_mxArray( GenericContainer const & gc, mxArray *& mx )
  {
    static string_view where{ "in GenericContainer_to_mxArray: " };
    mwSize             dims[2]{ 1, 1 };
    switch ( gc.get_type() )
    {
      case GC_type::NOTYPE:
      case GC_type::POINTER:
      case GC_type::VEC_POINTER: mx = mxCreateDoubleMatrix( 0, 0, mxREAL ); break;
      case GC_type::BOOL:
      {
        mxLogical val = gc.get_bool() ? 1 : 0;
        mx            = mxCreateLogicalScalar( val );
      }
      break;
      case GC_type::INTEGER:
        mx                                         = mxCreateNumericArray( 2, dims, mxINT32_CLASS, mxREAL );
        *static_cast<int32_t *>( mxGetData( mx ) ) = static_cast<int32_t>( gc.get_int() );
        break;
      case GC_type::LONG:
        mx                                         = mxCreateNumericArray( 2, dims, mxINT64_CLASS, mxREAL );
        *static_cast<int64_t *>( mxGetData( mx ) ) = static_cast<int64_t>( gc.get_long() );
        break;
      case GC_type::REAL: mx = mxCreateDoubleScalar( gc.get_real() ); break;
      case GC_type::COMPLEX:
      {
        mx = mxCreateNumericArray( 2, dims, mxDOUBLE_CLASS, mxCOMPLEX );
        real_type re, im;
        gc.get_complex_number( re, im );

#if MX_HAS_INTERLEAVED_COMPLEX
        mxComplexDouble * data = reinterpret_cast<mxComplexDouble *>( mxGetData( mx ) );
        data[0].real           = re;
        data[0].imag           = im;
#else
        *mxGetPr( mx ) = re;
        *mxGetPi( mx ) = im;
#endif
      }
      break;
      case GC_type::STRING: mx = mxCreateString( gc.get_string().c_str() ); break;
      case GC_type::VEC_BOOL:
      {
        mwSize const nelems = static_cast<mwSize>( gc.get_num_elements() );
        dims[0]             = nelems;
        mx                  = mxCreateNumericArray( 2, dims, mxLOGICAL_CLASS, mxREAL );
        mxLogical * ptr     = static_cast<mxLogical *>( mxGetData( mx ) );
        for ( mwSize i = 0; i < nelems; ++i ) ptr[i] = gc.get_bool_at( i, where );
      }
      break;
      case GC_type::VEC_INTEGER:
      {
        mwSize const nelems = static_cast<mwSize>( gc.get_num_elements() );
        dims[0]             = nelems;
        mx                  = mxCreateNumericArray( 2, dims, mxINT32_CLASS, mxREAL );
        int32_t * ptr       = static_cast<int32_t *>( mxGetData( mx ) );
        for ( mwSize i = 0; i < nelems; ++i ) ptr[i] = static_cast<int32_t>( gc.get_int_at( i, where ) );
      }
      break;
      case GC_type::VEC_LONG:
      {
        mwSize const nelems = static_cast<mwSize>( gc.get_num_elements() );
        dims[0]             = nelems;
        mx                  = mxCreateNumericArray( 2, dims, mxINT64_CLASS, mxREAL );
        int64_t * ptr       = static_cast<int64_t *>( mxGetData( mx ) );
        for ( mwSize i = 0; i < nelems; ++i ) ptr[i] = static_cast<int64_t>( gc.get_long_at( i, where ) );
      }
      break;
      case GC_type::VEC_REAL:
      {
        mwSize const nelems = static_cast<mwSize>( gc.get_num_elements() );
        dims[0]             = nelems;
        mx                  = mxCreateNumericArray( 2, dims, mxDOUBLE_CLASS, mxREAL );
        real_type * ptr     = mxGetPr( mx );
        for ( mwSize i = 0; i < nelems; ++i ) ptr[i] = gc.get_real_at( i, where );
      }
      break;
      case GC_type::VEC_COMPLEX:
      {
        mwSize const nelems = static_cast<mwSize>( gc.get_num_elements() );
        dims[0]             = nelems;
        mx                  = mxCreateNumericArray( 2, dims, mxDOUBLE_CLASS, mxCOMPLEX );

#if MX_HAS_INTERLEAVED_COMPLEX
        mxComplexDouble * data = reinterpret_cast<mxComplexDouble *>( mxGetData( mx ) );
        for ( mwSize i{ 0 }; i < nelems; ++i )
        {
          real_type re, im;
          gc.get_complex_number_at( i, re, im );
          data[i].real = re;
          data[i].imag = im;
        }
#else
        real_type * ptr = mxGetPr( mx );
        real_type * pti = mxGetPi( mx );
        for ( mwSize i = 0; i < nelems; ++i ) { gc.get_complex_number_at( i, ptr[i], pti[i] ); }
#endif
      }
      break;
      case GC_type::VEC_STRING:
      {
        mwSize const nelems = static_cast<mwSize>( gc.get_num_elements() );
        dims[0]             = nelems;
        mx                  = mxCreateCellMatrix( dims[0], dims[1] );
        for ( mwSize i{ 0 }; i < nelems; ++i )
          mxSetCell( mx, i, mxCreateString( gc.get_string_at( i, where ).c_str() ) );
      }
      break;
      case GC_type::MAT_INTEGER:
      {
        mwSize const nr = static_cast<mwSize>( gc.num_rows() );
        mwSize const nc = static_cast<mwSize>( gc.num_cols() );
        dims[0]         = nr;
        dims[1]         = nc;
        mx              = mxCreateNumericArray( 2, dims, mxINT32_CLASS, mxREAL );
        int32_t * ptr   = static_cast<int32_t *>( mxGetData( mx ) );
        mwSize    k     = 0;
        for ( mwSize j{ 0 }; j < nc; ++j )
          for ( mwSize i{ 0 }; i < nr; ++i ) ptr[k++] = static_cast<int32_t>( gc.get_int_at( i, j, where ) );
      }
      break;
      case GC_type::MAT_LONG:
      {
        mwSize const nr = static_cast<mwSize>( gc.num_rows() );
        mwSize const nc = static_cast<mwSize>( gc.num_cols() );
        dims[0]         = nr;
        dims[1]         = nc;
        mx              = mxCreateNumericArray( 2, dims, mxINT64_CLASS, mxREAL );
        int64_t * ptr   = static_cast<int64_t *>( mxGetData( mx ) );
        mwSize    k     = 0;
        for ( mwSize j{ 0 }; j < nc; ++j )
          for ( mwSize i{ 0 }; i < nr; ++i ) ptr[k++] = static_cast<int64_t>( gc.get_long_at( i, j, where ) );
      }
      break;
      case GC_type::MAT_REAL:
      {
        mwSize const nr = static_cast<mwSize>( gc.num_rows() );
        mwSize const nc = static_cast<mwSize>( gc.num_cols() );
        dims[0]         = nr;
        dims[1]         = nc;
        mx              = mxCreateNumericArray( 2, dims, mxDOUBLE_CLASS, mxREAL );
        real_type * ptr = mxGetPr( mx );
        mwSize      k   = 0;
        for ( mwSize j{ 0 }; j < nc; ++j )
          for ( mwSize i{ 0 }; i < nr; ++i ) ptr[k++] = gc.get_real_at( i, j, where );
      }
      break;
      case GC_type::MAT_COMPLEX:
      {
        mwSize const nr = static_cast<mwSize>( gc.num_rows() );
        mwSize const nc = static_cast<mwSize>( gc.num_cols() );
        dims[0]         = nr;
        dims[1]         = nc;
        mx              = mxCreateNumericArray( 2, dims, mxDOUBLE_CLASS, mxCOMPLEX );

#if MX_HAS_INTERLEAVED_COMPLEX
        mxComplexDouble * data = reinterpret_cast<mxComplexDouble *>( mxGetData( mx ) );
        mwSize            k    = 0;
        for ( mwSize j{ 0 }; j < nc; ++j )
        {
          for ( mwSize i{ 0 }; i < nr; ++i )
          {
            complex_type val = gc.get_complex_at( i, j, where );
            data[k].real     = val.real();
            data[k].imag     = val.imag();
            ++k;
          }
        }
#else
        real_type * ptr = mxGetPr( mx );
        real_type * pti = mxGetPi( mx );
        mwSize      k   = 0;
        for ( mwSize j{ 0 }; j < nc; ++j )
        {
          for ( mwSize i{ 0 }; i < nr; ++i )
          {
            complex_type val = gc.get_complex_at( i, j, where );
            ptr[k]           = val.real();
            pti[k]           = val.imag();
            ++k;
          }
        }
#endif
      }
      break;
      case GC_type::VECTOR:
      {
        mwSize const nelems = static_cast<mwSize>( gc.get_num_elements() );
        dims[0]             = nelems;
        mx                  = mxCreateCellMatrix( dims[0], dims[1] );
        for ( mwSize i = 0; i < nelems; ++i )
        {
          mxArray * mxi = nullptr;
          GenericContainer_to_mxArray( gc[i], mxi );
          if ( mxi != nullptr ) mxSetCell( mx, i, mxi );
        }
      }
      break;
      case GC_type::MAP:
      {
        map_type const &   mappa = gc.get_map();
        GC_assert(
          mappa.size() <= static_cast<size_t>( std::numeric_limits<int>::max() ),
          "GenericContainer_to_mxArray: too many fields for MATLAB struct"
        );
        int const nfield = static_cast<int>( mappa.size() );

        // the keys of a map can be any string, MATLAB field names cannot
        std::vector<std::string> names;
        names.reserve( mappa.size() );
        for ( auto const & kv : mappa ) names.push_back( kv.first );
        mx_make_valid_field_names( names );

        vector<char const *> fieldnames;
        fieldnames.reserve( names.size() );
        for ( auto const & n : names ) fieldnames.push_back( n.c_str() );

        mx = mxCreateStructMatrix( 1, 1, nfield, nfield > 0 ? fieldnames.data() : nullptr );
        GC_assert( mx != nullptr, "GenericContainer_to_mxArray: cannot create the struct" );

        int ifield = 0;
        for ( map_type::const_iterator im = mappa.begin(); im != mappa.end(); ++im, ++ifield )
        {
          mxArray * mxi = nullptr;
          GenericContainer_to_mxArray( im->second, mxi );
          if ( mxi != nullptr ) mxSetFieldByNumber( mx, 0, ifield, mxi );
        }
      }
      break;
    }
  }

}  // namespace GC_namespace
