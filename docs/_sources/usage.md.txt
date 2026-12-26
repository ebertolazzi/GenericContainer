# Getting started

`GenericContainer` is a C++20 class for heterogeneous, recursive data, with
optional bridges to JSON, YAML, TOML, Lua, MATLAB, C and Ruby.

- [GitHub repository](https://github.com/ebertolazzi/GenericContainer)

## Build and install

Requires **CMake ≥ 3.28** and a **C++20** compiler (Clang, GCC or MSVC).
Each enabled bridge needs its dependency (nlohmann/json, fkYAML, toml++,
Lua 5.4); they are taken from sibling checkouts or, with
`-DGENERIC_CONTAINER_ALLOW_NETWORK_FETCH=ON`, downloaded by `FetchContent`.

::::{tab-set}

:::{tab-item} CMake
```bash
cmake -S . -B build                             # configure (Release by default)
cmake --build build                             # build
ctest --test-dir build                          # run the test suite
cmake --install build --prefix /path/to/prefix  # install
```
:::

:::{tab-item} rake
```bash
rake build                   # configure and build
rake tests                   # unit tests
rake examples                # build and run the programs in examples/
rake install PREFIX=<dir>    # install headers, libraries and CMake package
rake doc                     # this documentation
```
:::

::::

The complete list of CMake options and `rake` tasks is in the
[installation guide](doxygen/html/_install).

## Use it from your project

::::{tab-set}

:::{tab-item} FetchContent
```cmake
include( FetchContent )
FetchContent_Declare(
  GenericContainer
  GIT_REPOSITORY https://github.com/ebertolazzi/GenericContainer.git
  GIT_TAG        <commit-or-tag>
)
set( BUILD_TESTING OFF )
FetchContent_MakeAvailable( GenericContainer )

target_link_libraries( my_app PRIVATE
  GenericContainer::GenericContainer
  GenericContainer::Toml             # optional: one target per bridge you use
)
```
:::

:::{tab-item} find_package
```cmake
find_package( GenericContainer REQUIRED )
target_link_libraries( my_app PRIVATE GenericContainer::GenericContainer GenericContainer::Yaml )
```
:::

:::{tab-item} Without CMake
```bash
c++ -std=c++20 -I<prefix>/include my_app.cc -L<prefix>/lib -lGenericContainer -o my_app
```
:::

::::

## First example

```cpp
#include "GenericContainer.hh"
using namespace GC_namespace;

GenericContainer gc;
gc["one"]   = 1;                  // integer
gc["two"]   = true;               // boolean
gc["three"] = 1.4;                // floating point
gc["four"]  = "pippo";            // string
gc["five"].set_vec_int( 10 );     // vector of 10 integers

vec_int_type & v = gc["five"].get_vec_int();
v[3] = 99;

auto & list = gc["items"].set_vector( 2 );   // nested data
list[0]["id"]   = 1;
list[0]["tags"] = vec_string_type{ "a", "b" };

gc.print( std::cout );
```

More programs, with their real output, are in the
[examples chapter](doxygen/html/_usage).
