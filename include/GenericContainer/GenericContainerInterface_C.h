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

/*
// file: GenericContainerCinterface.h
*/

//!
//! \addtogroup GC
//!
//! @{

#ifndef GENERIC_CONTAINER_INTERFACE_C_H
#define GENERIC_CONTAINER_INTERFACE_C_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

//!
//! \file GenericContainerInterface_C.h
//! \brief Plain C interface to GenericContainer.
//!
//! The functions operate on a set of named containers. One of them is the
//! *active* container and, inside it, a *head* points to the element that the
//! next `GC_get_*`, `GC_set_*` or `GC_push_*` call works on.
//!
//! \warning The interface keeps this state in global variables (the active
//! container, the head, the map-key iteration): it is NOT thread safe. All the
//! calls must come from one thread at a time, or be serialized by the caller.
//! Only the message returned by GC_last_error() is per-thread.
//!
//! \par Lifetime of returned C strings
//! `GC_get_string()`, `GC_get_string_at_pos()`, `GC_get_type_name()`,
//! `GC_get_next_key()` and `GC_last_error()` return pointers to storage owned by
//! the library. Do not free them. The pointers from `GC_get_string()` and
//! `GC_get_string_at_pos()` stay valid only until the container is modified
//! (any `GC_set_*`, `GC_push_*`, `GC_delete`, ...). The pointer from
//! `GC_get_next_key()` is valid until the next `GC_init_map_key()`; the one from
//! `GC_last_error()` until the next failing call in the same thread; those from
//! `GC_get_type_name()` are static. Copy the string if you need it longer.
//!
//! \note No C++ exception crosses this interface. Functions returning an error
//! code report failures (wrong type, negative size or index, NULL argument, ...)
//! with a nonzero code (GENERIC_CONTAINER_NO_DATA for caught errors) and print the
//! message on stderr. Getters report a failure by returning a neutral value: 0 for
//! integers and booleans, NaN for reals and for both parts of a complex, "" for
//! strings. Getters never modify the container.
//! The message of the last failure is available with GC_last_error().
//!

//!
//! \brief Error codes returned by the GenericContainer functions.
//!
enum GC_ErrorCodes {
  GENERIC_CONTAINER_OK = 0,     //!< success
  GENERIC_CONTAINER_BAD_TYPE,   //!< the element under the head has the wrong type
  GENERIC_CONTAINER_NO_DATA,    //!< no data under the head, or an error was caught (bad argument, ...); see GC_last_error()
  GENERIC_CONTAINER_NOT_EMPTY,  //!< the element under the head already holds a value of a different type
  GENERIC_CONTAINER_BAD_HEAD    //!< empty head stack or no active container
};

//!
//! \brief Type codes returned by GC_get_type().
//!
//! The values are those of the C++ enumeration `GC_type`, in this order.
//! GC_get_type() returns GC_TYPE_ERROR (-1) when no container is active.
//!
enum GC_TypeCodes {
  GC_TYPE_ERROR       = -1,  //!< No active container (not a stored type)
  GC_TYPE_NOTYPE      = 0,   //!< empty
  GC_TYPE_POINTER     = 1,   //!< opaque pointer `void *`
  GC_TYPE_BOOL        = 2,   //!< boolean, `GC_get_bool()`
  GC_TYPE_INTEGER     = 3,   //!< 32 bit integer, `GC_get_int()`
  GC_TYPE_LONG        = 4,   //!< 64 bit integer, `GC_get_long64()`
  GC_TYPE_REAL        = 5,   //!< double, `GC_get_real()`
  GC_TYPE_COMPLEX     = 6,   //!< complex number (real and imaginary parts)
  GC_TYPE_STRING      = 7,   //!< string, `GC_get_string()`
  GC_TYPE_VEC_POINTER = 8,   //!< vector of opaque pointers
  GC_TYPE_VEC_BOOL    = 9,   //!< vector of booleans
  GC_TYPE_VEC_INTEGER = 10,  //!< vector of 32 bit integers
  GC_TYPE_VEC_LONG    = 11,  //!< vector of 64 bit integers
  GC_TYPE_VEC_REAL    = 12,  //!< vector of doubles
  GC_TYPE_VEC_COMPLEX = 13,  //!< vector of complex numbers
  GC_TYPE_VEC_STRING  = 14,  //!< vector of strings
  GC_TYPE_MAT_INTEGER = 15,  //!< column-major matrix of 32 bit integers
  GC_TYPE_MAT_LONG    = 16,  //!< column-major matrix of 64 bit integers
  GC_TYPE_MAT_REAL    = 17,  //!< column-major matrix of doubles
  GC_TYPE_MAT_COMPLEX = 18,  //!< column-major matrix of complex numbers
  GC_TYPE_VECTOR      = 19,  //!< generic vector of containers
  GC_TYPE_MAP         = 20   //!< map string -> container
};

//! \struct c_complex_type
//! \brief A structure representing a complex number, with real and imaginary components.
typedef struct {
  double real;  //!< Real part of the complex number
  double imag;  //!< Imaginary part of the complex number
} c_complex_type;

//!
//! \brief Create a new GenericContainer object and make it the active one.
//!
//! If a container named `id` already exists it is NOT recreated: it becomes
//! the active one with its contents and its head unchanged (use GC_delete()
//! first for a fresh one, or GC_reset_head() to go back to its root).
//!
//! \param[in] id A string identifying the new GenericContainer object.
//! \return Error code: 0 = OK, GENERIC_CONTAINER_NO_DATA if `id` is NULL.
//!
int GC_new( char const id[] );

//!
//! \brief Select a GenericContainer object, making it the active one.
//!
//! The head of the container is left where it was. An unknown `id` is NOT an
//! error: a new empty container is created, exactly as GC_new() does.
//!
//! \param[in] id A string identifying the GenericContainer to select.
//! \return Error code: 0 = OK, GENERIC_CONTAINER_NO_DATA if `id` is NULL.
//!
int GC_select( char const id[] );

//!
//! \brief Delete a GenericContainer object.
//!
//! \param[in] id A string identifying the GenericContainer to delete.
//! \return Error code: 0 = OK.
//!
int GC_delete( char const id[] );

//!
//! \brief Fill a GenericContainer with test data.
//!
//! Selects the container (creating it if needed), discards its previous
//! contents, resets its head to the root and builds a sample vector.
//!
//! \param[in] id A string identifying the GenericContainer.
//! \return Error code: 0 = OK.
//!
int GC_fill_for_test( char const id[] );

//!
//! \brief Move the head pointer up one level in the GenericContainer.
//! \return Error code: 0 = OK; GENERIC_CONTAINER_NO_DATA if the head is
//!         already at the root (the root is never popped).
//!
int GC_pop_head( void );

//!
//! \brief Reset the head pointer to the first level in the GenericContainer.
//! \return Error code: 0 = OK.
//!
int GC_reset_head( void );

//!
//! \brief Dump the contents of the current GenericContainer.
//! \return Error code: 0 = OK.
//!
int GC_dump( void );

//!
//! \brief Print the content types of the current GenericContainer.
//! \return Error code: 0 = OK.
//!
int GC_print_content_types( void );

//!
//! \brief Retrieve the type of the current element pointed by the head in the GenericContainer.
//! \return One of the `GC_TypeCodes` values (GC_TYPE_NOTYPE for an empty
//!         element), or GC_TYPE_ERROR (-1) when no container is active.
//!         It is NOT an error code.
//!
int GC_get_type( void );

//!
//! \brief Message of the last failure of the calling thread.
//!
//! Every call that fails (a caught C++ exception, no active container, NULL
//! argument, negative size or index, wrong head type, ...) stores a short
//! message, in addition to the one printed on stderr for caught exceptions.
//! Successful calls do not clear it (like `errno`), so read it right after a
//! failure.
//!
//! \return The message, or an empty string if nothing failed yet. Never NULL.
//!         Valid until the next failing call in the same thread.
//!
char const * GC_last_error( void );

//!
//! \brief Retrieve the name of the type of the current element in the GenericContainer.
//! \return The type name as a string (static storage); "" if no container is active
//!         (the error "no active container" is then recorded, see GC_last_error()).
//!
char const * GC_get_type_name( void );

//!
//! \brief Get a pointer to the internal memory of the GenericContainer object.
//!
//! The container is selected (and created if it does not exist, as GC_select()
//! does). The pointer is a `GC_namespace::GenericContainer *` to the ROOT of the
//! container, valid until GC_delete() of that id.
//!
//! \warning The head (see GC_push_vector_position() and GC_push_map_position())
//! points INTO the elements of the container. If C++ code modifies the container
//! through this pointer in a way that replaces or reallocates elements (set_*,
//! resize, clear, assigning another container, ...), a head that is not at the
//! root dangles. Call GC_reset_head() BEFORE using the pointer, and again after
//! the modification and before any other `GC_*` call. The same holds for the
//! strings returned by GC_get_string().
//!
//! \param[in] id A string identifying the GenericContainer.
//! \return Pointer to the root of the container, NULL on failure.
//!
void * GC_mem_ptr( char const id[] );

// -----------------------------------------------------------------------------

//!
//! Set actual pointed element of `GenericContainer` to `bool` with value `a`
//!
//! \param[in] a boolean to be stored
//! \return error code, 0 = OK
//!
int GC_set_bool( int a );

//!
//! \brief Set the current element of the `GenericContainer` to an integer value.
//!
//! This function assigns the integer value `a` to the currently selected element
//! of the `GenericContainer`. If the element is not of the correct type,
//! an error code will be returned.
//!
//! \param[in] a Integer value to be stored.
//! \return Error code: 0 = OK, other values indicate failure.
//!
int GC_set_int( int a );

//!
//! \brief Set the current element of the `GenericContainer` to a real number.
//!
//! This function assigns the double-precision floating-point value `a` to the
//! currently selected element of the `GenericContainer`. If the element is not
//! of the correct type, an error code will be returned.
//!
//! \param[in] a Double value (real number) to be stored.
//! \return Error code: 0 = OK, other values indicate failure.
//!
int GC_set_real( double a );

//!
//! \brief Set the current element of the `GenericContainer` to a complex number.
//!
//! This function stores a complex number represented by the structure
//! `c_complex_type` in the currently selected element of the `GenericContainer`.
//! If the element is not of the correct type, an error code will be returned.
//!
//! \param[in] a Pointer to a `c_complex_type` structure containing the real and
//!              imaginary parts of the complex number.
//! \return Error code: 0 = OK, other values indicate failure.
//!
int GC_set_complex( c_complex_type const * a );

//!
//! \brief Set the current element of the `GenericContainer` to a complex number using real and imaginary parts.
//!
//! This function stores a complex number directly using its real (`re`) and
//! imaginary (`im`) parts in the currently selected element of the
//! `GenericContainer`. If the element is not of the correct type, an error code
//! will be returned.
//!
//! \param[in] re Real part of the complex number.
//! \param[in] im Imaginary part of the complex number.
//! \return Error code: 0 = OK, other values indicate failure.
//!
int GC_set_complex2( double re, double im );

//!
//! \brief Set the current element of the `GenericContainer` to a string.
//!
//! This function stores a string `a` in the currently selected element of the
//! `GenericContainer`. If the element is not of the correct type, an error code
//! will be returned.
//!
//! \param[in] a C-string to be stored (null-terminated).
//! \return Error code: 0 = OK, other values indicate failure
//!         (GENERIC_CONTAINER_NO_DATA if `a` is NULL).
//!
int GC_set_string( char const a[] );

// -----------------------------------------------------------------------------

//!
//! \brief Retrieve the boolean value from the current element of the `GenericContainer`.
//!
//! This function returns the boolean value (stored as an integer) from the
//! currently selected element of the `GenericContainer`. If the element is not
//! of the correct type, an error code or unexpected value may be returned.
//!
//! \return The boolean value (as integer, 0 = false, 1 = true).
//!
int GC_get_bool( void );

//!
//! \brief Retrieve the integer value from the current element of the `GenericContainer`.
//!
//! This function returns the integer value from the currently selected element
//! of the `GenericContainer`. If the element is not of the correct type, an
//! error code or unexpected value may be returned.
//!
//! \return The integer value.
//!
int GC_get_int( void );

//!
//! \brief Retrieve the long integer value from the current element of the `GenericContainer`.
//!
//! This function returns the long integer value from the currently selected
//! element of the `GenericContainer`. If the element is not of the correct type,
//! an error code or unexpected value may be returned.
//!
//! \return The long integer value.
//! \note `long` is 32 bit on Windows: use GC_get_long64() for the full range.
//!
long GC_get_long( void );

//!
//! \brief Retrieve the integer value of the current element as `int64_t`.
//!
//! The element must be a `long_type` or an `int_type` (the latter is widened).
//!
//! \return The value; 0 on failure (see GC_last_error()).
//!
int64_t GC_get_long64( void );

//!
//! \brief Set the current element to a 64 bit integer (`long_type`).
//!
//! \param[in] a The value, any `int64_t`.
//! \return Error code: 0 = OK.
//!
int GC_set_long( int64_t a );

//!
//! \brief Append a 64 bit integer to the current vector.
//!
//! As GC_push_int(), but a vector of `int_type` is promoted to a vector of
//! `long_type` (no value is lost).
//!
//! \param[in] a The value, any `int64_t`.
//! \return Error code: 0 = OK.
//!
int GC_push_long( int64_t a );

//!
//! \brief Retrieve element `pos` of the current vector as `int64_t`.
//!
//! The element must belong to a vector of `long_type`, of `int_type`, or to a
//! generic vector whose element is an `int_type` or `long_type`.
//!
//! \param[in] pos Index (0-based).
//! \return The value; 0 on failure (see GC_last_error()).
//!
int64_t GC_get_long_at_pos( int pos );

//!
//! \brief Retrieve entry `(i,j)` of the current matrix of `int_type`.
//!
//! \param[in] i Row index (0-based).
//! \param[in] j Column index (0-based).
//! \return The value; 0 on failure (see GC_last_error()).
//!
int GC_get_int_at_coor( int i, int j );

//!
//! \brief Retrieve entry `(i,j)` of the current matrix of `long_type` (or `int_type`) as `int64_t`.
//!
//! \param[in] i Row index (0-based).
//! \param[in] j Column index (0-based).
//! \return The value; 0 on failure (see GC_last_error()).
//!
int64_t GC_get_long_at_coor( int i, int j );

//!
//! \brief Retrieve the real number value from the current element of the `GenericContainer`.
//!
//! This function returns the floating-point value from the currently selected
//! element of the `GenericContainer`. If the element is not of the correct type,
//! an error code or unexpected value may be returned.
//!
//! \return The floating-point value.
//!
double GC_get_real( void );

//!
//! \brief Retrieve the complex number from the current element of the `GenericContainer`.
//!
//! This function returns the complex number (as a `c_complex_type` structure)
//! from the currently selected element of the `GenericContainer`. If the element
//! is not of the correct type, an error code or unexpected value may be returned.
//!
//! \return The complex number value as `c_complex_type`.
//!
c_complex_type GC_get_complex( void );

//!
//! \brief Retrieve the real part of a complex number from the current element of the `GenericContainer`.
//!
//! This function returns the real part of a complex number stored in the
//! currently selected element of the `GenericContainer`. If the element is not
//! of the correct type, an error code or unexpected value may be returned.
//!
//! \return The real part of the complex number.
//!
double GC_get_complex_re( void );

//!
//! \brief Retrieve the imaginary part of a complex number from the current element of the `GenericContainer`.
//!
//! This function returns the imaginary part of a complex number stored in the
//! currently selected element of the `GenericContainer`. If the element is not
//! of the correct type, an error code or unexpected value may be returned.
//!
//! \return The imaginary part of the complex number.
//!
double GC_get_complex_im( void );

//!
//! \brief Retrieve the string from the current element of the `GenericContainer`.
//!
//! This function returns the C-string stored in the currently selected element
//! of the `GenericContainer`. If the element is not of the correct type, an
//! error code or unexpected value may be returned.
//!
//! \return The C-string (null-terminated).
//!
char const * GC_get_string( void );

// -----------------------------------------------------------------------------

//!
//! \brief Append a boolean value to the currently selected vector of booleans in the `GenericContainer`.
//!
//! This function pushes a boolean value (stored as an integer) to the end of
//! the vector of booleans in the currently selected element of the
//! `GenericContainer`. If the element is not of the correct type or is not a
//! vector, an error code will be returned.
//!
//! \param[in] a Boolean value (stored as an integer) to be appended.
//! \return Error code: 0 = OK, other values indicate failure.
//!
int GC_push_bool( int a );

//!
//! \brief Append an integer value to the currently selected vector of integers in the `GenericContainer`.
//!
//! This function pushes an integer value `a` to the end of the vector of
//! integers in the currently selected element of the `GenericContainer`. If the
//! element is not of the correct type or is not a vector, an error code will be
//! returned.
//!
//! \param[in] a Integer value to be appended.
//! \return Error code: 0 = OK, other values indicate failure.
//!
int GC_push_int( int a );

//!
//! \brief Append a floating-point value to the currently selected vector of real numbers in the `GenericContainer`.
//!
//! This function pushes a real number `a` (double precision) to the end of the
//! vector of real numbers in the currently selected element of the
//! `GenericContainer`. If the element is not of the correct type or is not a
//! vector, an error code will be returned.
//!
//! \param[in] a Real number (double precision) to be appended.
//! \return Error code: 0 = OK, other values indicate failure.
//!
int GC_push_real( double a );

//!
//! \brief Append a complex number to the currently selected vector of complex numbers in the `GenericContainer`.
//!
//! This function pushes a complex number `a` to the end of the vector of complex
//! numbers in the currently selected element of the `GenericContainer`. If the
//! element is not of the correct type or is not a vector, an error code will be
//! returned.
//!
//! \param[in] a Pointer to a `c_complex_type` structure containing the complex number.
//! \return Error code: 0 = OK, other values indicate failure.
//!
int GC_push_complex( c_complex_type const * a );

//!
//! \brief Append a complex number to the currently selected vector using real and imaginary parts.
//!
//! This function pushes a complex number, specified by its real (`re`) and
//! imaginary (`im`) parts, to the end of the vector of complex numbers in the
//! currently selected element of the `GenericContainer`. If the element is not
//! of the correct type or is not a vector, an error code will be returned.
//!
//! \param[in] re Real part of the complex number.
//! \param[in] im Imaginary part of the complex number.
//! \return Error code: 0 = OK, other values indicate failure.
//!
int GC_push_complex2( double re, double im );

//!
//! \brief Append a string to the currently selected vector of strings in the `GenericContainer`.
//!
//! This function pushes a string `a` to the end of the vector of strings in the
//! currently selected element of the `GenericContainer`. If the element is not
//! of the correct type or is not a vector, an error code will be returned.
//!
//! \param[in] a C-string (null-terminated) to be appended.
//! \return Error code: 0 = OK, other values indicate failure
//!         (GENERIC_CONTAINER_NO_DATA if `a` is NULL).
//!
int GC_push_string( char const a[] );

// -----------------------------------------------------------------------------

//!
//! \brief Retrieve a boolean value at a specified position from a vector of booleans in the `GenericContainer`.
//!
//! This function retrieves the boolean value (stored as an integer) at position
//! `pos` from a vector of booleans in the currently selected element of the
//! `GenericContainer`. If the element is not a vector or if `pos` is out of
//! range, an error code or unexpected value may be returned.
//!
//! \param[in] pos Index position of the value to be retrieved.
//! \return The boolean value at the specified position.
//!
int GC_get_bool_at_pos( int pos );

//!
//! \brief Retrieve an integer value at a specified position from a vector of integers in the `GenericContainer`.
//!
//! This function retrieves the integer value at position `pos` from a vector of
//! integers in the currently selected element of the `GenericContainer`. If the
//! element is not a vector or if `pos` is out of range, an error code or
//! unexpected value may be returned.
//!
//! \param[in] pos Index position of the value to be retrieved.
//! \return The integer value at the specified position.
//!
int GC_get_int_at_pos( int pos );

//!
//! \brief Retrieve a real number at a specified position from a vector of real numbers in the `GenericContainer`.
//!
//! This function retrieves the floating-point value at position `pos` from a
//! vector of real numbers in the currently selected element of the
//! `GenericContainer`. If the element is not a vector or if `pos` is out of
//! range, an error code or unexpected value may be returned.
//!
//! \param[in] pos Index position of the value to be retrieved.
//! \return The floating-point value at the specified position.
//!
double GC_get_real_at_pos( int pos );

//!
//! \brief Retrieve a complex number at a specified position from a vector of complex numbers in the `GenericContainer`.
//!
//! This function retrieves the complex number (as a `c_complex_type` structure)
//! at position `pos` from a vector of complex numbers in the currently selected
//! element of the `GenericContainer`. If the element is not a vector or if `pos`
//! is out of range, an error code or unexpected value may be returned.
//!
//! \param[in] pos Index position of the value to be retrieved.
//! \return The complex number at the specified position.
//!
c_complex_type GC_get_complex_at_pos( int pos );

//!
//! \brief Retrieve the real part of a complex number at a specified position from a vector of complex numbers.
//!
//! This function retrieves the real part of a complex number at position `pos`
//! from a vector of complex numbers in the currently selected element of the
//! `GenericContainer`. If the element is not a vector or if `pos` is out of
//! range, an error code or unexpected value may be returned.
//!
//! \param[in] pos Index position of the value to be retrieved.
//! \return The real part of the complex number at the specified position.

//!
double GC_get_complex_real_at_pos( int pos );

//!
//! \brief Retrieve the imaginary part of a complex number at a specified position from a vector of complex numbers.
//!
//! This function retrieves the imaginary part of a complex number at position
//! `pos` from a vector of complex numbers in the currently selected element of
//! the `GenericContainer`. If the element is not a vector or if `pos` is out of
//! range, an error code or unexpected value may be returned.
//!
//! \param[in] pos Index position of the value to be retrieved.
//! \return The imaginary part of the complex number at the specified position.
//!
double GC_get_complex_imag_at_pos( int pos );

//!
//! \brief Retrieve a string at a specified position from a vector of strings in the `GenericContainer`.
//!
//! This function retrieves the C-string stored at position `pos` from a vector
//! of strings in the currently selected element of the `GenericContainer`. If
//! the element is not a vector or if `pos` is out of range, an error code or
//! unexpected value may be returned.
//!
//! \param[in] pos Index position of the string to be retrieved.
//! \return The C-string (null-terminated) at the specified position.
//!
char const * GC_get_string_at_pos( int pos );

// -----------------------------------------------------------------------------

//!
//! \brief Retrieve a real number at the specified row and column from a matrix of real numbers in the `GenericContainer`.
//!
//! This function retrieves a floating-point value at the matrix coordinates
//! (row `i`, column `j`) from a matrix of real numbers in the currently selected
//! element of the `GenericContainer`. If the element is not a matrix or if the
//! coordinates are out of range, an error code or unexpected value may be
//! returned.
//!
//! \param[in] i Row index of the value to be retrieved.
//! \param[in] j Column index of the value to be retrieved.
//! \return The floating-point value at the specified coordinates.
//!
double GC_get_real_at_coor( int i, int j );

//!
//! \brief Retrieve a complex number at the specified row and column from a matrix of complex numbers.
//!
//! This function retrieves the complex number (as a `c_complex_type` structure)
//! at the matrix coordinates (row `i`, column `j`) from a matrix of complex
//! numbers in the currently selected element of the `GenericContainer`. If the
//! element is not a matrix or if the coordinates are out of range, an error code
//! or unexpected value may be returned.
//!
//! \param[in] i Row index of the value to be retrieved.
//! \param[in] j Column index of the value to be retrieved.
//! \return The complex number at the specified coordinates.
//!
c_complex_type GC_get_complex_at_coor( int i, int j );

//!
//! \brief Retrieve the real part of a complex number at the specified row and column from a matrix.
//!
//! This function retrieves the real part of a complex number at the matrix
//! coordinates (row `i`, column `j`) from a matrix of complex numbers in the
//! currently selected element of the `GenericContainer`. If the element is not
//! a matrix or if the coordinates are out of range, an error code or unexpected
//! value may be returned.
//!
//! \param[in] i Row index of the value to be retrieved.
//! \param[in] j Column index of the value to be retrieved.
//! \return The real part of the complex number at the specified coordinates.
//!
double GC_get_complex_real_at_coor( int i, int j );

//!
//! \brief Retrieve the imaginary part of a complex number at the specified row and column from a matrix.
//!
//! This function retrieves the imaginary part of a complex number at the matrix
//! coordinates (row `i`, column `j`) from a matrix of complex numbers in the
//! currently selected element of the `GenericContainer`. If the element is not
//! a matrix or if the coordinates are out of range, an error code or unexpected
//! value may be returned.
//!
//! \param[in] i Row index of the value to be retrieved.
//! \param[in] j Column index of the value to be retrieved.
//! \return The imaginary part of the complex number at the specified coordinates.
//!
double GC_get_complex_imag_at_coor( int i, int j );

// -----------------------------------------------------------------------------

//!
//! \brief Initialize the current element of the `GenericContainer` to an empty vector of booleans.
//!
//! This function sets the currently selected element of the `GenericContainer`
//! to an empty vector of booleans (size 0).
//!
//! \return Error code: 0 = OK, other values indicate failure.
//!
int GC_set_empty_vector_of_bool( void );

//!
//! \brief Initialize the current element of the `GenericContainer` to an empty vector of integers.
//!
//! This function sets the currently selected element of the `GenericContainer`
//! to an empty vector of integers (size 0).
//!
//! \return Error code: 0 = OK, other values indicate failure.
//!
int GC_set_empty_vector_of_int( void );

//!
//! \brief Initialize the current element of the `GenericContainer` to an empty vector of real numbers.
//!
//! This function sets the currently selected element of the `GenericContainer`
//! to an empty vector of real numbers (size 0).
//!
//! \return Error code: 0 = OK, other values indicate failure.
//!
int GC_set_empty_vector_of_real( void );

//!
//! \brief Initialize the current element to an empty vector of 64 bit integers.
//!
//! \return Error code: 0 = OK, other values indicate failure.
//!
int GC_set_empty_vector_of_long( void );

//!
//! \brief Initialize the current element of the `GenericContainer` to an empty vector of complex numbers.
//!
//! This function sets the currently selected element of the `GenericContainer`
//! to an empty vector of complex numbers (size 0).
//!
//! \return Error code: 0 = OK, other values indicate failure.
//!
int GC_set_empty_vector_of_complex( void );

//!
//! \brief Initialize the current element of the `GenericContainer` to an empty vector of strings.
//!
//! This function sets the currently selected element of the `GenericContainer`
//! to an empty vector of strings (size 0).
//!
//! \return Error code: 0 = OK, other values indicate failure.
//!
int GC_set_empty_vector_of_string( void );

// -----------------------------------------------------------------------------

//!
//! \brief Set the current element of the `GenericContainer` to a vector of booleans, and copy the provided values.
//!
//! This function sets the currently selected element of the `GenericContainer`
//! to a vector of booleans with `nelem` elements, copying the boolean values
//! from the provided array `a`.
//!
//! \param[in] a     Array of boolean values (stored as integers) to be copied.
//! \param[in] nelem Number of elements in the array `a`.
//! \return Error code: 0 = OK, other values indicate failure.
//!
int GC_set_vector_of_bool( int const * a, int nelem );

//!
//! \brief Set the current element of the `GenericContainer` to a vector of integers, and copy the provided values.
//!
//! This function sets the currently selected element of the `GenericContainer`
//! to a vector of integers with `nelem` elements, copying the integer values
//! from the provided array `a`.
//!
//! \param[in] a     Array of integer values to be copied.
//! \param[in] nelem Number of elements in the array `a`.
//! \return Error code: 0 = OK, other values indicate failure.
//!
int GC_set_vector_of_int( int const * a, int nelem );

//!
//! \brief Set the current element to a vector of 64 bit integers, copying the values.
//!
//! \param[in] a     Array of `int64_t` values to be copied.
//! \param[in] nelem Number of elements in the array `a`.
//! \return Error code: 0 = OK, GENERIC_CONTAINER_NO_DATA if `nelem` is negative
//!         or `a` is NULL with `nelem` > 0.
//!
int GC_set_vector_of_long( int64_t const * a, int nelem );

//!
//! \brief Set the current element of the `GenericContainer` to a vector of real numbers, and copy the provided values.
//!
//! This function sets the currently selected element of the `GenericContainer`
//! to a vector of real numbers (`double`) with `nelem` elements, copying the
//! values from the provided array `a`.
//!
//! \param[in] a     Array of floating-point values to be copied.
//! \param[in] nelem Number of elements in the array `a`.
//! \return Error code: 0 = OK, other values indicate failure.
//!
int GC_set_vector_of_real( double const * a, int nelem );

//!
//! \brief Set the current element of the `GenericContainer` to a vector of complex numbers, and copy the provided values.
//!
//! This function sets the currently selected element of the `GenericContainer`
//! to a vector of complex numbers with `nelem` elements, copying the real and
//! imaginary parts of each complex number from the provided arrays `re` and `im`.
//!
//! \param[in] re    Array of real parts of complex numbers to be copied.
//! \param[in] im    Array of imaginary parts of complex numbers to be copied.
//! \param[in] nelem Number of elements in the arrays `re` and `im`.
//! \return Error code: 0 = OK, other values indicate failure.
//!
int GC_set_vector_of_complex( double const * re, double const * im, int nelem );

//!
//! \brief Set the current element of the `GenericContainer` to a vector of strings, and copy the provided values.
//!
//! This function sets the currently selected element of the `GenericContainer`
//! to a vector of strings with `nelem` elements, copying the strings from the
//! provided array `a`.
//!
//! \param[in] a     Array of C-strings (null-terminated) to be copied.
//! \param[in] nelem Number of elements in the array `a`.
//! \return Error code: 0 = OK, other values indicate failure.
//!
int GC_set_vector_of_string( char const ** a, int nelem );

// -----------------------------------------------------------------------------

//!
//! \brief Set the current element of the `GenericContainer` to a vector of `GenericContainer` elements with the specified size.
//!
//! This function initializes the currently selected element of the
//! `GenericContainer` to a vector of `GenericContainer` elements, with `nelem`
//! elements. The insertion point is set to the first element.
//!
//! \param[in] nelem Number of `GenericContainer` elements to be created.
//! \return Error code: 0 = OK, other values indicate failure.
//!
int GC_set_vector( int nelem );

//!
//! \brief Set the current element of the `GenericContainer` to an empty vector of `GenericContainer` elements.
//!
//! This function initializes the currently selected element of the
//! `GenericContainer` to an empty vector of `GenericContainer` elements.
//!
//! \return Error code: 0 = OK, other values indicate failure.
//!
int GC_set_empty_vector( void );

//!
//! \brief Retrieve the number of elements in the current vector of the `GenericContainer`.
//!
//! This function returns the number of elements in the currently selected vector
//! of the `GenericContainer`. If the element is not a vector, an error code or
//! unexpected value may be returned.
//!
//! \return The number of elements in the current vector, or an error code.
//!
int GC_get_vector_size( void );

//!
//! \brief Retrieve the number of rows in the current matrix of the `GenericContainer`.
//!
//! This function returns the number of rows in the currently selected matrix of
//! the `GenericContainer`. If the element is not a matrix, an error code or
//! unexpected value may be returned.
//!
//! \return The number of rows in the current matrix, or an error code.
//!
int GC_get_matrix_num_rows( void );

//!
//! \brief Retrieve the number of columns in the current matrix of the `GenericContainer`.
//!
//! This function returns the number of columns in the currently selected matrix
//! of the `GenericContainer`. If the element is not a matrix, an error code or
//! unexpected value may be returned.
//!
//! \return The number of columns in the current matrix, or an error code.
//!
int GC_get_matrix_num_cols( void );

//!
//! \brief Set the insertion point in the current vector of the `GenericContainer`.
//!
//! This function sets the insertion point to the element at position `pos` in
//! the currently selected generic vector (see GC_set_vector()). If the element
//! is not a generic vector, or `pos` is negative or greater than the current
//! size, an error code is returned. With `pos` equal to the size, the vector
//! grows by one empty element (append); larger indexes are rejected so a wrong
//! index cannot trigger a huge allocation.
//!
//! \param[in] pos Index position where the insertion point is set.
//! \return Error code: 0 = OK, other values indicate failure.
//!
int GC_push_vector_position( int pos );

// -----------------------------------------------------------------------------

//!
//! \brief Initialize the current element of the `GenericContainer` to a map.
//!
//! This function sets the currently selected element of the `GenericContainer`
//! to an empty map. If the element is not of the correct type, an error code
//! will be returned.
//!
//! \return Error code: 0 = OK, other values indicate failure.
//!
int GC_set_map( void );

//!
//! \brief Initialize the current element as a map key in the `GenericContainer`.
//!
//! This function sets the current element of the `GenericContainer` as a key
//! for a map. If the element is not of the correct type, an error code will be
//! returned.
//!
//! \return Error code: 0 = OK, other values indicate failure.
//!
int GC_init_map_key( void );

//!
//! \brief Retrieve the key of the next element in a map from the `GenericContainer`.
//!
//! This function returns the next key of the map selected by the last
//! `GC_init_map_key()`. The keys are copied when `GC_init_map_key()` is called,
//! so modifying the container during the iteration is safe (the iteration
//! still lists the keys present at that moment).
//!
//! \return The key as a C-string (null-terminated), valid until the next
//!         `GC_init_map_key()`; an empty string
//!         when the keys are exhausted, no iteration was started or no
//!         container is active.
//!         An empty string is also a legal key: do not use it to detect the end
//!         of the iteration, use GC_has_next_key().
//!
char const * GC_get_next_key( void );

//!
//! \brief Tell whether `GC_get_next_key()` has more keys to return.
//!
//! \return 1 if a key is pending, 0 if the keys listed by the last
//!         `GC_init_map_key()` are exhausted (or no iteration was started),
//!         -1 if no container is active. Typical loop:
//! \code
//! GC_init_map_key();
//! while ( GC_has_next_key() == 1 ) { char const * k = GC_get_next_key(); ... }
//! \endcode
//!
int GC_has_next_key( void );

//!
//! \brief Number of entries of the map under the head.
//!
//! \return The size (0 for an empty map), or -1 if no container is active or
//!         the current element is not a map (see GC_last_error()).
//!
int GC_get_map_size( void );

//!
//! \brief Set the insertion point to the specified key in the current map of the `GenericContainer`.
//!
//! This function sets the insertion point to the map element associated with
//! the specified key `pos`. A missing key is NOT an error: it is created (an
//! empty element) and becomes the insertion point. An error code is returned
//! if the element is not a map or `pos` is NULL.
//!
//! \param[in] pos C-string representing the key.
//! \return Error code: 0 = OK, other values indicate failure.
//!
int GC_push_map_position( char const pos[] );

#ifdef __cplusplus
}
#endif

#endif

//!
//! @}
//!

/*
// eof: GenericContainerCinterface.hh
*/
