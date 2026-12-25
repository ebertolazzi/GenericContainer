/****************************************************************************\
  Copyright (c) Enrico Bertolazzi 2014
  See file license.txt
\****************************************************************************/

#include "GenericContainer.hh"
#include "GenericContainerInterface_matlab.hh"
#include "mex.h"

#include <cstdio>
#include <sstream>

namespace GC_namespace
{

  extern "C" void mexFunction( int nlhs, mxArray * plhs[], int nrhs, mxArray const * prhs[] )
  {
    if ( nrhs != 1 ) mexErrMsgIdAndTxt( "GenericContainer:test_gc:nrhs", "usage: out = test_gc( x )" );
    if ( nlhs > 1 ) mexErrMsgIdAndTxt( "GenericContainer:test_gc:nlhs", "too many output arguments" );

    // fixed buffer: mexErrMsgIdAndTxt does not unwind the C++ stack
    char msg[512];
    msg[0] = '\0';
    try
    {
      GenericContainer gc;
      mxArray_to_GenericContainer( prhs[0], gc );
      GenericContainer_to_mxArray( gc, plhs[0] );
      return;
    }
    catch ( std::exception & exc )
    {
      std::snprintf( msg, sizeof( msg ), "%s", exc.what() );
    }
    catch ( ... )
    {
      std::snprintf( msg, sizeof( msg ), "unknown exception" );
    }
    mexErrMsgIdAndTxt( "GenericContainer:test_gc:error", "%s", msg );
  }

}  // namespace GC_namespace
