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

#ifndef GENERIC_CONTAINER_INTERFACE_LUA_HH
#define GENERIC_CONTAINER_INTERFACE_LUA_HH

#ifdef __clang__
#pragma clang diagnostic ignored "-Wpoison-system-directories"
#endif

#include "GenericContainer.hh"

namespace GC_namespace
{

  //!
  //! \addtogroup LUA
  //!
  //! @{
  //!
  //! \par Conversion rules, Lua to GenericContainer
  //! - Lua integer: `INTEGER` if it fits in 32 bits, `LONG` otherwise; Lua float: `REAL` (`3.0` stays `REAL`);
  //!   boolean and string (embedded zeros preserved): `BOOL` and `STRING`.
  //! - A table whose keys are exactly `1..n` is a vector: `VEC_BOOL`, `VEC_INTEGER`, `VEC_LONG`, `VEC_REAL`
  //!   or `VEC_STRING` when all the elements have that type (integers and floats mixed give `VEC_REAL` when
  //!   every integer is exactly representable as a double), a generic `VECTOR` otherwise.
  //! - Any other table (string keys, holes, key `0`, negative or fractional keys) is a `MAP`. Numeric keys
  //!   become their text form (`"1"`, `"-5"`, `"2.5"`); two keys with the same text (`1` and `"1"`) are an error.
  //!   An empty table is an empty `MAP`.
  //! - Functions, userdata and threads nested in a table are skipped in a map and leave an empty element in a
  //!   vector; a table key that is neither a number nor a string is an error.
  //! - Limits (an exception is thrown, never a crash): tables nested more than 200 levels (this also catches
  //!   cyclic tables) and more than 4194304 entries in one conversion (shared sub-tables such as
  //!   `t = {t, t}` repeated 40 times expand exponentially).
  //!
  //! \par Conversion rules, GenericContainer to Lua
  //! - `BOOL`, `INTEGER`, `LONG`, `REAL`, `STRING` become boolean, integer, integer, float, string.
  //! - `VEC_*` and `VECTOR` become arrays `1..n`; `MAP` becomes a table with string keys.
  //! - `COMPLEX` becomes `{re = ..., im = ...}`; `VEC_COMPLEX` an array of such tables.
  //! - `MAT_INTEGER`, `MAT_LONG`, `MAT_REAL`, `MAT_COMPLEX` become an array of ROWS: `m[i][j]` is the element
  //!   in row `i`, column `j` (both 1-based) of the (column-major) matrix.
  //! - `NOTYPE` (nil, only as the whole value, e.g. to clear a global), `POINTER` and `VEC_POINTER` cannot be
  //!   represented: nested in a vector or a map they throw `std::runtime_error` naming the path
  //!   (`$.a[2].b`) instead of leaving a hole in the array or losing the key.
  //! - Same nesting limit (200 levels) as the opposite direction.
  //!
  //! \par Round trips are not the identity
  //! An empty vector comes back as an empty `MAP`. Map keys stay strings: the Lua table `{10, 20, x = 3}`
  //! becomes the `MAP` with keys `"1"`, `"2"`, `"x"`, and sending that `MAP` back to Lua gives string keys
  //! `"1"` and `"2"` (not the integers 1 and 2): converting canonical decimal keys back to integers
  //! would corrupt genuine string keys such as `"1"`, so the asymmetry is kept and documented.
  //! `COMPLEX` and matrices come back as a `MAP` `{re,im}` and as a `VECTOR` of typed vectors respectively.
  //!
  //! \par Error handling
  //! All the entry points run the code that can raise a Lua error (metamethods of `_G`, out of memory) in
  //! `lua_pcall`: Lua errors and C++ exceptions are reported as `std::runtime_error`, the Lua stack height is
  //! restored on exit, and the global accessors honour `__index`/`__newindex` of `_G`. Errors of
  //! Lua code carry a traceback.

  //!
  //! \brief Convert a Lua global variable to a `GenericContainer`.
  //!
  //! This function retrieves the value of a Lua global variable and converts it into
  //! a `GenericContainer` object. This allows easy access to Lua data from C++.
  //!
  //! @param[in]  void_L     Pointer to the Lua interpreter (lua_State).
  //! @param[in]  global_var Name of the Lua global variable to convert.
  //! @param[out] gc         The resulting `GenericContainer`.
  //!
  void Lua_global_to_GC( void * void_L, char const * global_var, GenericContainer & gc );

  //!
  //! \brief Convert a `GenericContainer` to a Lua global variable.
  //!
  //! This function converts the contents of a `GenericContainer` and stores it in a
  //! Lua global variable. It allows passing data from C++ to Lua.
  //!
  //! \param[in] void_L     Pointer to the Lua interpreter (lua_State).
  //! \param[in] gc         The `GenericContainer` to be converted.
  //! \param[in] global_var Name of the Lua global variable where the result will be stored.
  //!
  void Lua_GC_to_global( void * void_L, GenericContainer const & gc, char const * global_var );

  //!
  //! \brief A class implementing a simple Lua interpreter.
  //!
  //! The `LuaInterpreter` class provides an interface for loading and executing Lua scripts,
  //! as well as interacting with Lua global variables using the `GenericContainer`.
  //!
  class LuaInterpreter
  {
    //! Lua interpreter status (lua_State pointer)
    /* lua_State * */ void * void_L;

  public:
    //! The raw `lua_State *` owned by this interpreter (null after a move). It stays owned by
    //! the interpreter: do not close it. Useful to use the Lua C API directly.
    //!
    //! \return The `lua_State *` (as `void *`), or null after a move.
    //!
    void * state() const { return void_L; }

    //! Constructor that initializes the Lua interpreter.
    LuaInterpreter();

    //! Destructor that closes the Lua interpreter (nothing to close after a move).
    ~LuaInterpreter();

    //! The interpreter owns its `lua_State`: it cannot be copied (that would close it twice).
    LuaInterpreter( LuaInterpreter const & )             = delete;

    //! Copy assignment (deleted, see the copy constructor).
    //!
    //! \return Not applicable (deleted).
    //!
    LuaInterpreter & operator=( LuaInterpreter const & ) = delete;

    //! Move constructor: takes over the `lua_State`, the source is left empty (every method of
    //! an empty interpreter throws "lua_State invalid").
    //!
    //! \param[in,out] rhs Interpreter to take the state from.
    //!
    LuaInterpreter( LuaInterpreter && rhs ) noexcept;

    //! Move assignment: closes the current `lua_State` and takes over that of `rhs`.
    //!
    //! \param[in,out] rhs Interpreter to take the state from.
    //! \return `*this`.
    //!
    LuaInterpreter & operator=( LuaInterpreter && rhs ) noexcept;

    //!
    //! \brief Execute a Lua command string.
    //!
    //! This function allows you to run arbitrary Lua code passed as a string.
    //!
    //! \param[in] cmd Lua command to execute.
    //!
    void execute( char const cmd[] );

    //!
    //! \brief Call a Lua function with arguments from a `GenericContainer`.
    //!
    //! This function invokes a Lua function and passes the arguments stored in a `GenericContainer`.
    //! The result of the function is returned in another `GenericContainer`.
    //!
    //! \param[in]  arguments `GenericContainer` containing the Lua function name and arguments.
    //! \param[out] res       `GenericContainer` where the result of the Lua function will be stored.
    //!
    void call( GenericContainer const & arguments, GenericContainer & res );

    //!
    //! \brief Load and execute a Lua script file.
    //!
    //! This function reads and executes a Lua script from a file.
    //!
    //! \param[in] fname Name of the Lua script file.
    //!
    void do_file( char const fname[] );

    //!
    //! \brief Store a `GenericContainer` as a Lua global variable.
    //!
    //! This function converts a `GenericContainer` into a Lua global variable.
    //!
    //! \param[in] gc         The `GenericContainer` to convert.
    //! \param[in] global_var Name of the Lua global variable.
    //!
    void GC_to_global( GenericContainer const & gc, char const global_var[] )
    {
      Lua_GC_to_global( void_L, gc, global_var );
    }

    //!
    //! \brief Convert a Lua global variable into a `GenericContainer`.
    //!
    //! This function retrieves a Lua global variable and converts it into a `GenericContainer`.
    //!
    //! \param[in]  var Name of the Lua global variable.
    //! \param[out] gc  `GenericContainer` where the Lua variable will be stored.
    //!
    void global_to_GC( char const var[], GenericContainer & gc ) { Lua_global_to_GC( void_L, var, gc ); }

    //!
    //! \brief Launch an interactive Lua interpreter mode.
    //!
    //! This function starts an interactive Lua session, allowing users to enter and execute Lua commands.
    //! It accepts the options of the stand-alone `lua` program (`-e`, `-l`, `-i`, `-v`, `-E`, `--`, script).
    //! `-E` ignores `LUA_INIT`, `LUA_PATH` and `LUA_CPATH` (the latter two are reset to the compiled-in
    //! defaults even though the libraries of this state were already open).
    //!
    //! \note Not reentrant and not usable from two threads at once (the SIGINT handler needs process-wide
    //! state): a concurrent or nested call throws.
    //!
    //! \param[in] argc Number of arguments; only `argv[0..argc-1]` are read (`argv[argc]` need not be null,
    //!                  a null entry ends the list). A null `argv` means no arguments.
    //! \param[in] argv List of command-line arguments.
    //! \param[in] messages Messages printed by `-v` and at start-up: an array terminated by a null pointer, or null.
    //! \param[in] prompt Prompt string printed before the results (null: the default `"> "`).
    //! \return `EXIT_SUCCESS` on success, `EXIT_FAILURE` otherwise.
    //!
    int interactive(
      int           argc,
      char const ** argv,
      char const ** messages,
      char const *  prompt );  // launch interpret mode
  };

  //!
  //! @}
  //!

}  // namespace GC_namespace

#endif
