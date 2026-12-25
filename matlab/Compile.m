clc;

NAMES = { 'test_gc', 'print_recursive' };

% Only the core library is needed by the mex files (the JSON/YAML/TOML
% bridges in ../interfaces are optional and not used here).
% The library requires C++20 (std::format).
disp('---------------------------------------------------------');
SRCS = [...
  '../src/GenericContainer.cc ', ...
  '../src/GenericContainerCollapse.cc ', ...
  '../src/GenericContainerPromote.cc ', ...
  '../src/GenericContainerSerialize.cc ', ...
  '../src/GenericContainerSupport.cc ', ...
  '../src/GenericContainerTables.cc ', ...
  'GenericContainerInterface_matlab.cc' ...
];

% output directory (default: this directory)
if ~exist('GC_MEX_OUTDIR','var'), GC_MEX_OUTDIR = '.'; end

for k=1:numel(NAMES)
  N=NAMES{k};
  fprintf(1,'Compiling: %s\n',N);

  CMD = ['mex -I../include -I../include/GenericContainer -outdir "',GC_MEX_OUTDIR,'" -output ',N,' -largeArrayDims mex_',N,'.cc ', SRCS];
  if isunix
    CMD = [CMD, ' CXXFLAGS="\$CXXFLAGS -std=c++20 -Wall -O2 -g"'];
  elseif ispc
    CMD = [CMD, ' COMPFLAGS="\$COMPFLAGS /std:c++20"'];
  end
  disp(CMD);
  eval(CMD);
end
disp('----------------------- DONE ----------------------------');
