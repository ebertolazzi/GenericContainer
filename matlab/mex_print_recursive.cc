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
    if ( nrhs != 1 ) mexErrMsgIdAndTxt( "GenericContainer:print_recursive:nrhs", "usage: print_recursive( x )" );
    if ( nlhs > 0 ) mexErrMsgIdAndTxt( "GenericContainer:print_recursive:nlhs", "print_recursive returns no value" );
    (void) plhs;

    // fixed buffer: mexErrMsgIdAndTxt does not unwind the C++ stack
    char msg[512];
    msg[0] = '\0';
    try
    {
      GenericContainer gc;
      mxArray_to_GenericContainer( prhs[0], gc );
      mexPrint( gc );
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
    mexErrMsgIdAndTxt( "GenericContainer:print_recursive:error", "%s", msg );
  }

}  // namespace GC_namespace
