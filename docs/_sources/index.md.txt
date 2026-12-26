# GenericContainer

```{image} images/GC-new.jpeg
:alt: GenericContainer
:class: spl-logo dark-light
:align: center
:width: 220px
```

<p class="spl-tagline">
A single C++20 type that holds anything, with bridges to JSON, YAML, TOML,
Lua, MATLAB, C and Ruby.
</p>

**GenericContainer** stores heterogeneous and possibly recursive data:
booleans, integers, reals, complex numbers, strings, dense vectors and
column-major matrices, and arbitrarily nested vectors and maps of other
containers. Typed accessors check the stored type, copies are deep, and
optional bridges read and write JSON (`nlohmann::json`), YAML, TOML and Lua
tables, or exchange data with MATLAB and plain C.

```cpp
#include "GenericContainer.hh"
using namespace GC_namespace;

GenericContainer gc;
gc["name"]     = "probe-7";
gc["active"]   = true;
gc["readings"] = vec_real_type{ 1.5, 2.75, 3.0 };
gc["meta"]["id"] = 42;

std::cout << gc["readings"].get_real_at( 1 ) << "\n"; // 2.75
```

## Explore the documentation

::::{grid} 1 2 3 3
:gutter: 3

:::{grid-item-card} {octicon}`rocket;1.5em;sd-mr-1` Getting started
:link: usage
:link-type: doc

Build and install the library, CMake options, use it from your own project.
:::

:::{grid-item-card} {octicon}`mortar-board;1.5em;sd-mr-1` Manual
:link: doxygen/html/index
:link-type: doc

Introduction, eighteen complete examples with their output, and a quick
reference of the most used member functions.
:::

:::{grid-item-card} {octicon}`code;1.5em;sd-mr-1` C++ API reference
:link: index_CPP
:link-type: doc

Every class, method and type of namespace `GC_namespace`, generated from
the header comments.
:::

:::{grid-item-card} {octicon}`plug;1.5em;sd-mr-1` Bridges
:link: bridges
:link-type: doc

JSON, YAML, TOML and Lua readers/writers; MATLAB `mxArray` conversion; the C,
FFI and Ruby interfaces.
:::

:::{grid-item-card} {octicon}`law;1.5em;sd-mr-1` License & author
:link: LICENSE
:link-type: doc

BSD 2-clause license. Written by Enrico Bertolazzi, University of Trento.
:::

::::

## Build in one minute

::::{tab-set}

:::{tab-item} CMake
```bash
cmake -S . -B build              # configure (Release by default)
cmake --build build              # build
ctest --test-dir build           # run the test suite
cmake --install build --prefix /path/to/prefix
```
:::

:::{tab-item} rake
```bash
rake build   # configure and build the library
rake tests   # build and run the unit tests
rake doc     # build this documentation
```
:::

:::{tab-item} FetchContent
```cmake
include( FetchContent )
FetchContent_Declare(
  GenericContainer
  GIT_REPOSITORY https://github.com/ebertolazzi/GenericContainer.git
  GIT_TAG        <commit-or-tag>   # pin it for reproducible builds
)
set( BUILD_TESTING OFF )
FetchContent_MakeAvailable( GenericContainer )

target_link_libraries( my_app PRIVATE GenericContainer::GenericContainer )
```
:::

::::

Requires CMake ≥ 3.28 and a C++20 compiler (Clang, GCC or MSVC). The source
code is on [GitHub](https://github.com/ebertolazzi/GenericContainer); see the
[README](https://github.com/ebertolazzi/GenericContainer#readme) for all the
CMake options.

```{toctree}
:hidden:
:maxdepth: 2

Getting started <usage>
Manual <doxygen/html/index>
C++ API <index_CPP>
Bridges <bridges>
Author <author>
License <LICENSE>
```
