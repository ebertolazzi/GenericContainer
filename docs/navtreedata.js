/*
 @licstart  The following is the entire license notice for the JavaScript code in this file.

 The MIT License (MIT)

 Copyright (C) 1997-2020 by Dimitri van Heesch

 Permission is hereby granted, free of charge, to any person obtaining a copy of this software
 and associated documentation files (the "Software"), to deal in the Software without restriction,
 including without limitation the rights to use, copy, modify, merge, publish, distribute,
 sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is
 furnished to do so, subject to the following conditions:

 The above copyright notice and this permission notice shall be included in all copies or
 substantial portions of the Software.

 THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING
 BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND
 NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM,
 DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.

 @licend  The above is the entire license notice for the JavaScript code in this file
*/
var NAVTREE =
[
  [ "GenericContainer", "index.html", [
    [ "Introduction", "d4/d8e/_introduction.html", [
      [ "What GenericContainer is", "d4/d8e/_introduction.html#intro_what", null ],
      [ "Supported types", "d4/d8e/_introduction.html#intro_types", null ],
      [ "How values are stored and read", "d4/d8e/_introduction.html#intro_rules", null ],
      [ "A first example", "d4/d8e/_introduction.html#intro_example", null ]
    ] ],
    [ "Installation guide", "df/d70/_install.html", [
      [ "Requirements", "df/d70/_install.html#install_req", null ],
      [ "Building with CMake", "df/d70/_install.html#install_build", [
        [ "Where the dependencies come from", "df/d70/_install.html#install_deps", null ],
        [ "Configure options", "df/d70/_install.html#install_options", null ],
        [ "Installed files", "df/d70/_install.html#install_layout", null ]
      ] ],
      [ "Using Rake", "df/d70/_install.html#install_rake", null ],
      [ "Using the library from your project", "df/d70/_install.html#install_use", [
        [ "With FetchContent", "df/d70/_install.html#install_fetch", null ],
        [ "With an installed package", "df/d70/_install.html#install_findpackage", null ],
        [ "Without CMake", "df/d70/_install.html#install_manual", null ]
      ] ],
      [ "Building this manual", "df/d70/_install.html#install_docs", null ]
    ] ],
    [ "Examples", "dc/dbb/_usage.html", [
      [ "Example 1: Basic scalars", "dc/dbb/_usage.html#usage_ex01", null ],
      [ "Example 2: Assigning values", "dc/dbb/_usage.html#usage_ex02", null ],
      [ "Example 3: Maps", "dc/dbb/_usage.html#usage_ex03", null ],
      [ "Example 4: Nested containers", "dc/dbb/_usage.html#usage_ex04", null ],
      [ "Example 5: Typed vectors inside containers", "dc/dbb/_usage.html#usage_ex05", null ],
      [ "Example 6: C interface", "dc/dbb/_usage.html#usage_ex06", null ],
      [ "Example 7: Reading tabular data", "dc/dbb/_usage.html#usage_ex07", null ],
      [ "Example 8: Matrices", "dc/dbb/_usage.html#usage_ex08", null ],
      [ "Example 9: Binary serialization", "dc/dbb/_usage.html#usage_ex09", null ],
      [ "Example 10: Two ways to read a table", "dc/dbb/_usage.html#usage_ex10", null ],
      [ "Example 11: Reading YAML", "dc/dbb/_usage.html#usage_ex11", null ],
      [ "Example 12: Writing YAML", "dc/dbb/_usage.html#usage_ex12", null ],
      [ "Example 13: JSON and YAML", "dc/dbb/_usage.html#usage_ex13", null ],
      [ "Example 14: Parsing JSON from strings", "dc/dbb/_usage.html#usage_ex14", null ],
      [ "Example 15: JSON and binary round trip", "dc/dbb/_usage.html#usage_ex15", null ],
      [ "Example 16: JSON to YAML on files", "dc/dbb/_usage.html#usage_ex16", null ],
      [ "Example 17: Lookup with alternative keys", "dc/dbb/_usage.html#usage_ex17", null ],
      [ "Example 18: TOML", "dc/dbb/_usage.html#usage_ex18", null ]
    ] ],
    [ "Quick Reference", "dc/d2e/_quick.html", null ],
    [ "Matlab Support", "d0/d01/_matlab.html", null ],
    [ "Lua Support", "d3/d90/_lua.html", [
      [ "The embedded interpreter", "d3/d90/_lua.html#lua_interp", null ],
      [ "Conversion rules", "d3/d90/_lua.html#lua_rules", null ],
      [ "Example programs", "d3/d90/_lua.html#lua_examples", null ]
    ] ],
    [ "C, FFI and Ruby interfaces", "db/dc1/_c_interface.html", [
      [ "The GC_ interface", "db/dc1/_c_interface.html#capi_model", [
        [ "Return values and errors", "db/dc1/_c_interface.html#capi_errors", null ],
        [ "Function groups", "db/dc1/_c_interface.html#capi_reference", null ]
      ] ],
      [ "The gc_ handle interface", "db/dc1/_c_interface.html#ffi_model", null ],
      [ "Ruby", "db/dc1/_c_interface.html#ruby_binding", null ]
    ] ],
    [ "Deprecated List", "da/d58/deprecated.html", null ],
    [ "Topics", "topics.html", "topics" ],
    [ "Namespaces", "namespaces.html", [
      [ "Namespace List", "namespaces.html", "namespaces_dup" ],
      [ "Namespace Members", "namespacemembers.html", [
        [ "All", "namespacemembers.html", null ],
        [ "Functions", "namespacemembers_func.html", null ],
        [ "Variables", "namespacemembers_vars.html", null ],
        [ "Typedefs", "namespacemembers_type.html", null ],
        [ "Enumerations", "namespacemembers_enum.html", null ]
      ] ]
    ] ],
    [ "Concepts", "concepts.html", "concepts" ],
    [ "Classes", "annotated.html", [
      [ "Class List", "annotated.html", "annotated_dup" ],
      [ "Class Index", "classes.html", null ],
      [ "Hierarchy", "hierarchy.html", "hierarchy" ],
      [ "Class Members", "functions.html", [
        [ "All", "functions.html", "functions_dup" ],
        [ "Functions", "functions_func.html", "functions_func" ],
        [ "Variables", "functions_vars.html", null ],
        [ "Typedefs", "functions_type.html", null ]
      ] ]
    ] ],
    [ "Files", "files.html", [
      [ "File List", "files.html", "files_dup" ],
      [ "Globals", "globals.html", [
        [ "All", "globals.html", null ],
        [ "Functions", "globals_func.html", null ],
        [ "Typedefs", "globals_type.html", null ],
        [ "Enumerations", "globals_enum.html", null ],
        [ "Enumerator", "globals_eval.html", null ],
        [ "Macros", "globals_defs.html", null ]
      ] ]
    ] ]
  ] ]
];

var NAVTREEINDEX =
[
"annotated.html",
"d9/d35/class_g_c__namespace_1_1_generic_container.html#a0b6058b08fabce1667ab63d445de199c",
"d9/d35/class_g_c__namespace_1_1_generic_container.html#a63ad02097f6aa464a00b13e97fc5f5ad",
"d9/d35/class_g_c__namespace_1_1_generic_container.html#ab09a76575d59fead7f452f04a00a395a",
"db/de3/group___g_c.html",
"functions_func_l.html"
];

const SYNCONMSG = 'click to disable panel synchronization';
const SYNCOFFMSG = 'click to enable panel synchronization';
const LISTOFALLMEMBERS = 'List of all members';