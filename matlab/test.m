B.fieldA  = {1,2,3,'pippo'};
B.fieldB  = [1,1,2];
B.fieldC  = 'stringa';
S         = [ 1 0 2 9; 0 0 2 3; 2 0 0 0; 1 0 -2 -2 ];
S1        = [ 1 0 2 9; 0 0 2 3; 2+1i 0 0 0; 1 0 -2 -2 ];
A.vector  = [1,2,3,4];
A.string  = 'pippo';
A.strings = { 'pippo', 'pluto', 'paperino' };
A.struct1  = { 'paperino', [1 2], [1 2; 3 5] };
A.struct2  = { B, sparse(S), sparse(S1) };

fprintf(1,'\n\n* * * * * input * * * * *\n');
print_recursive(A);
RES = test_gc(A);
%
fprintf(1,'\n\n* * * * * output * * * * *\n');
print_recursive(RES);
%test_gc(A.');


fprintf(1,'\n\n* * * * * input * * * * *\n');
print_recursive([ 1 2 3; 4 5 6]);
RES = test_gc([ 1 2 3; 4 5 6]);
%
fprintf(1,'\n\n* * * * * output * * * * *\n');
print_recursive(RES);
%test_gc(A.');


% ---- type mapping checks (errors out if the mapping changes) ----
% vectors are exported as columns, integer classes follow the GC type
% (int_type -> int32, long_type -> int64), logical vectors stay logical
r = test_gc( [1 2 3] );          assert( isa(r,'double') && isequal(size(r),[3 1]) );
r = test_gc( int32([1 2 3]) );   assert( isa(r,'int32')  && isequal(size(r),[3 1]) );
r = test_gc( int64([1 2 3]) );   assert( isa(r,'int64')  && isequal(size(r),[3 1]) );
r = test_gc( int32(7) );         assert( isa(r,'int32') );
r = test_gc( int64(7) );         assert( isa(r,'int64') );
r = test_gc( int32([1 2;3 4]) ); assert( isa(r,'int32') && isequal(r,int32([1 2;3 4])) );
r = test_gc( { 1, 'a' } );       assert( iscell(r) && isequal(size(r),[2 1]) );
r = test_gc( [true false true] );assert( islogical(r) && isequal(r,[true;false;true]) );
% a logical matrix has no GenericContainer type: one logical vector per row
r = test_gc( logical([1 0 1; 0 0 1]) );
assert( iscell(r) && isequal(size(r),[2 1]) && isequal(r{1},[true;false;true]) && isequal(r{2},[false;false;true]) );
fprintf(1,'\ntype mapping checks: OK\n');
