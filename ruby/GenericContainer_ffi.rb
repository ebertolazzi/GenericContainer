#--------------------------------------------------------------------------#
#                                                                          |
#  Copyright (C) 2013                                                      |
#                                                                          |
#         , __                 , __                                        |
#        /|/  \               /|/  \                                       |
#         | __/ _   ,_         | __/ _   ,_                                |
#         |   \|/  /  |  |   | |   \|/  /  |  |   |                        |
#         |(__/|__/   |_/ \_/|/|(__/|__/   |_/ \_/|/                       |
#                       /|                   /|                            |
#                       \|                   \|                            |
#                                                                          |
#      E.Bertolazzi                                                        |
#      Dipartimento di Ingegneria Industriale                              |
#      Università degli Studi di Trento                                    |
#      email: enrico.bertolazzi@unitn.it                                   |
#                                                                          |
#--------------------------------------------------------------------------#

require 'ffi'

module GenericContainer

  extend FFI::Library

  # Error codes of the C interface (enum GC_ErrorCodes)
  GENERIC_CONTAINER_OK        = 0
  GENERIC_CONTAINER_BAD_TYPE  = 1
  GENERIC_CONTAINER_NO_DATA   = 2
  GENERIC_CONTAINER_NOT_EMPTY = 3
  GENERIC_CONTAINER_BAD_HEAD  = 4

  # A constant, not an instance variable of the module: the instance methods of
  # GenericContainer::GenericContainer (below) must see it too.
  ERROR_MESSAGES = [ "Generic Container, ok",
                     "Generic Container, bad type",
                     "Generic Container, no data",
                     "Generic Container, not empty",
                     "Generic Container, bad head" ].freeze

  # Raise a RuntimeError unless the C error code `ok` is 0. The message of the
  # failure reported by the library (GC_last_error) is appended.
  def self.check_error(ok)
    return if ok == GENERIC_CONTAINER_OK
    msg = ERROR_MESSAGES[ok] || "Generic Container, error code #{ok}"
    detail = self.GC_last_error
    msg = "#{msg}: #{detail}" unless detail.nil? or detail.empty?
    raise RuntimeError, msg
  end

  if @libGenericContainer then
    ffi_lib @libGenericContainer
  else
    HOST_OS  = RbConfig::CONFIG['host_os']
    @libname = "GenericContainer"
    @ext     = ".noextension"
    case HOST_OS
    when /mac|darwin/
      @ext = ".dylib";
    when /linux|cygwin|bsd/
      @ext = ".so";
    when /mswin|win|mingw/
      @ext = ".dll";
    end
    ffi_lib [ @libname+@ext,
              "./lib/"+@libname+@ext,
              "../lib/"+@libname+@ext,
              "./libs/"+@libname+@ext,
              "../libs/"+@libname+@ext,
              "lib"+@libname+@ext,
              "./lib/lib"+@libname+@ext,
              "../lib/lib"+@libname+@ext,
              "./libs/lib"+@libname+@ext,
              "../libs/lib"+@libname+@ext ]
  end

  attach_function :GC_new,                        [ :string ], :int
  attach_function :GC_select,                     [ :string ], :int
  attach_function :GC_delete,                     [ :string ], :int
  attach_function :GC_fill_for_test,              [ :string ], :int

  # head movement
  attach_function :GC_pop_head,                   [], :int
  attach_function :GC_reset_head,                 [], :int

  attach_function :GC_get_type,                   [], :int
  attach_function :GC_last_error,                 [], :string
  attach_function :GC_get_type_name,              [], :string
  attach_function :GC_dump,                       [], :int
  attach_function :GC_mem_ptr,                    [ :string ], :pointer

  # set
  attach_function :GC_set_bool,                   [ :int ], :int
  attach_function :GC_set_int,                    [ :int ], :int
  attach_function :GC_set_long,                   [ :int64 ], :int
  attach_function :GC_set_real,                   [ :double ], :int
  attach_function :GC_set_complex2,               [ :double, :double ], :int
  attach_function :GC_set_string,                 [ :string ], :int

  # get
  attach_function :GC_get_bool,                   [], :int
  attach_function :GC_get_int,                    [], :int
  attach_function :GC_get_long,                   [], :long
  attach_function :GC_get_long64,                 [], :int64
  attach_function :GC_get_real,                   [], :double
  attach_function :GC_get_complex_re,             [], :double
  attach_function :GC_get_complex_im,             [], :double
  attach_function :GC_get_string,                 [], :string

  # push
  attach_function :GC_push_bool,                  [ :int ], :int
  attach_function :GC_push_int,                   [ :int ], :int
  attach_function :GC_push_long,                  [ :int64 ], :int
  attach_function :GC_push_real,                  [ :double ], :int
  attach_function :GC_push_complex2,              [ :double, :double ], :int
  attach_function :GC_push_string,                [ :string ], :int

  # get with position
  attach_function :GC_get_bool_at_pos,            [ :int ], :int
  attach_function :GC_get_int_at_pos,             [ :int ], :int
  attach_function :GC_get_long_at_pos,            [ :int ], :int64
  attach_function :GC_get_real_at_pos,            [ :int ], :double
  attach_function :GC_get_complex_real_at_pos,    [ :int ], :double
  attach_function :GC_get_complex_imag_at_pos,    [ :int ], :double
  attach_function :GC_get_string_at_pos,          [ :int ], :string

  attach_function :GC_get_matrix_num_rows,        [], :int
  attach_function :GC_get_matrix_num_cols,        [], :int

  attach_function :GC_get_int_at_coor,            [ :int, :int ], :int
  attach_function :GC_get_long_at_coor,           [ :int, :int ], :int64
  attach_function :GC_get_real_at_coor,           [ :int, :int ], :double
  attach_function :GC_get_complex_real_at_coor,   [ :int, :int ], :double
  attach_function :GC_get_complex_imag_at_coor,   [ :int, :int ], :double

  # empty vectors
  attach_function :GC_set_empty_vector_of_bool,   [], :int
  attach_function :GC_set_empty_vector_of_int,    [], :int
  attach_function :GC_set_empty_vector_of_real,   [], :int
  attach_function :GC_set_empty_vector_of_complex,[], :int
  attach_function :GC_set_empty_vector_of_string, [], :int

  # vectors not used
  #attach_function :GC_set_vector_of_bool,         [ :pointer, :int ], :int
  #attach_function :GC_set_vector_of_int,          [ :pointer, :int ], :int
  #attach_function :GC_set_vector_of_real,         [ :pointer, :int ], :int
  #attach_function :GC_set_vector_of_complex,      [ :pointer, :int ], :int
  #attach_function :GC_set_vector_of_string,       [ :pointer, :int ], :int

  # generic vector
  attach_function :GC_set_vector,                 [ :int ], :int
  attach_function :GC_set_empty_vector,           [], :int
  attach_function :GC_push_vector_position,       [ :int ], :int
  attach_function :GC_get_vector_size,            [], :int

  # generic map
  attach_function :GC_set_map,                    [], :int
  attach_function :GC_init_map_key,               [], :int
  attach_function :GC_get_map_size,               [], :int
  attach_function :GC_has_next_key,               [], :int
  attach_function :GC_get_next_key,               [], :string
  attach_function :GC_push_map_position,          [ :string ], :int

  #
  #   ____  ____    _           _               _
  #  / ___|/ ___|  | |_ ___    | |__   __ _ ___| |__
  # | |  _| |      | __/ _ \   | '_ \ / _` / __| '_ \
  # | |_| | |___   | || (_) |  | | | | (_| \__ \ | | |
  #  \____|\____|___\__\___/___|_| |_|\__,_|___/_| |_|
  #            |_____|    |_____|
  #
  # Integers: the C `int` setters overflow (silently truncated by FFI or a
  # RangeError) outside the 32 bit range, so a value that does not fit goes through
  # the 64 bit entry points. Values in the int32 range keep the int_type storage,
  # which is what the previous versions produced.
  INT32_RANGE = (-2**31)..(2**31 - 1)
  INT64_RANGE = (-2**63)..(2**63 - 1)

  def self.checkInt64(var)
    raise RangeError, "Integer #{var} does not fit in 64 bits" unless INT64_RANGE.cover?(var)
  end

  def self.setInteger(var)
    self.checkInt64 var
    return INT32_RANGE.cover?(var) ? self.GC_set_int(var) : self.GC_set_long(var)
  end

  def self.pushInteger(var)
    self.checkInt64 var
    return INT32_RANGE.cover?(var) ? self.GC_push_int(var) : self.GC_push_long(var)
  end

  def self.toBoolVector
    nelem = self.GC_get_vector_size
    res = []
    (0..nelem-1).each { |i| res << (self.GC_get_bool_at_pos(i) != 0) }
    return res
  end

  def self.toIntVector
    nelem = self.GC_get_vector_size
    res = []
    (0..nelem-1).each { |i| res << self.GC_get_int_at_pos(i) }
    return res
  end

  def self.toLongVector
    nelem = self.GC_get_vector_size
    res = []
    (0..nelem-1).each { |i| res << self.GC_get_long_at_pos(i) }
    return res
  end

  def self.toRealVector
    nelem = self.GC_get_vector_size
    res = []
    (0..nelem-1).each { |i| res << self.GC_get_real_at_pos(i) }
    return res
  end

  def self.toComplexVector
    nelem = self.GC_get_vector_size
    res = []
    (0..nelem-1).each { |i| res << [ self.GC_get_complex_real_at_pos(i), self.GC_get_complex_imag_at_pos(i) ] }
    return res
  end

  def self.toStringVector
    nelem = self.GC_get_vector_size
    res = []
    (0..nelem-1).each { |i| res << self.GC_get_string_at_pos(i) }
    return res
  end

  def self.toVector
    nelem = self.GC_get_vector_size
    res = []
    (0..nelem-1).each do |i|
      ok = self.GC_push_vector_position i
      self.check_error ok
      res << self.GC_to_hash
      ok = self.GC_pop_head
      self.check_error ok
    end
    return res
  end

  def self.toIntMatrix
    nr  = self.GC_get_matrix_num_rows
    nc  = self.GC_get_matrix_num_cols
    res = []
    (0...nr).each do |i|
      row = []
      (0...nc).each { |j| row << self.GC_get_int_at_coor(i,j) }
      res << row
    end
    return res
  end

  def self.toLongMatrix
    nr  = self.GC_get_matrix_num_rows
    nc  = self.GC_get_matrix_num_cols
    res = []
    (0...nr).each do |i|
      row = []
      (0...nc).each { |j| row << self.GC_get_long_at_coor(i,j) }
      res << row
    end
    return res
  end

  def self.toRealMatrix
    nr  = self.GC_get_matrix_num_rows
    nc  = self.GC_get_matrix_num_cols
    res = []
    (0...nr).each do |i|
      row = []
      (0...nc).each do |j|
        row << self.GC_get_real_at_coor(i,j)
      end
      res << row
    end
    return res
  end

  def self.toComplexMatrix
    nr  = self.GC_get_matrix_num_rows
    nc  = self.GC_get_matrix_num_cols
    res = []
    (0...nr).each do |i|
      row = []
      (0...nc).each do |j|
        row << [ self.GC_get_complex_real_at_coor(i,j), self.GC_get_complex_imag_at_coor(i,j) ]
      end
      res << row
    end
    return res
  end

  def self.toMixedHash
    #self.GC_get_map
    keys = []
    ok = self.GC_init_map_key
    self.check_error ok
    # The C side returns "" (truthy in Ruby, and also a legal key) when the keys
    # are exhausted: test GC_has_next_key, never the key itself.
    while self.GC_has_next_key == 1 do keys << self.GC_get_next_key end
    res = {}
    keys.each do |key|
      ok = self.GC_push_map_position key
      self.check_error ok
      res[key.to_sym] = self.GC_to_hash
      ok = self.GC_pop_head
      self.check_error ok
    end
    return res
  end

  def self.GC_to_hash
    type = self.GC_get_type_name
    case type
    #when /NOTYPE/
    #when /pointer/
    when /^bool_type$/
      res = (self.GC_get_bool != 0)
    when /^int_type$/
      res = self.GC_get_int
    when /^long_type$/
      # GC_get_long returns a C `long` (32 bit on Windows): use the int64 getter
      res = self.GC_get_long64
    when /^real_type$/
      res = self.GC_get_real
    when /^complex_type$/
      # same convention as the complex vectors/matrices: [ real, imag ]
      res = [ self.GC_get_complex_re, self.GC_get_complex_im ]
    when /^string_type$/
      res = self.GC_get_string
    when /^vec_bool_type$/
      res = self.toBoolVector
    when /^vec_int_type$/
      res = self.toIntVector
    when /^vec_long_type$/
      res = self.toLongVector
    when /^vec_real_type$/
      res = self.toRealVector
    when /^vec_string_type$/
      res = self.toStringVector
    when /^vec_complex_type$/
      res = self.toComplexVector
    when /^mat_int_type$/
      res = self.toIntMatrix
    when /^mat_long_type$/
      res = self.toLongMatrix
    when /^mat_real_type$/
      res = self.toRealMatrix
    when /^mat_complex_type$/
      res = self.toComplexMatrix
    when /^vector_type$/
      res = self.toVector
    when /^map_type$/
      res = self.toMixedHash
    else
      puts "GC_to_hash #{self.GC_get_type_name} not managed"
      res = nil
    end
    return res
  end
  #
  #    ____  ____      __                         _               _
  #   / ___|/ ___|    / _|_ __ ___  _ __ ___     | |__   __ _ ___| |__
  #  | |  _| |       | |_| '__/ _ \| '_ ` _ \    | '_ \ / _` / __| '_ \
  #  | |_| | |___    |  _| | | (_) | | | | | |   | | | | (_| \__ \ | | |
  #   \____|\____|___|_| |_|  \___/|_| |_| |_|___|_| |_|\__,_|___/_| |_|
  #             |_____|                     |_____|
  #
  # Largest magnitude such that every Integer converts to Float exactly
  EXACT_FLOAT_INT = 2**53

  # Choose the typed vector from ALL the elements (not only the first one):
  #   all bool                      -> vector of bool
  #   all Integer                   -> vector of int (long if needed)
  #   Integer + Float, every Integer exactly representable as a Float
  #                                 -> vector of real
  #   all String/Symbol             -> vector of string
  #   anything else (also empty)    -> generic vector (fromVector), nothing lost
  def self.addToVector(vec)
    if vec.all? { |v| v.kind_of?(TrueClass) or v.kind_of?(FalseClass) } and not vec.empty? then
      kind = :bool
    elsif vec.all? { |v| v.kind_of?(Integer) } and not vec.empty? then
      kind = :int
    elsif vec.all? { |v| v.kind_of?(Float) or v.kind_of?(Integer) } and vec.any? { |v| v.kind_of?(Float) } and
          vec.all? { |v| !v.kind_of?(Integer) or v.abs <= EXACT_FLOAT_INT } then
      kind = :real
    elsif vec.all? { |v| v.kind_of?(String) or v.kind_of?(Symbol) } and not vec.empty? then
      kind = :string
    else
      self.fromVector vec
      return
    end
    case kind
    when :bool
      ok = self.GC_set_empty_vector_of_bool
    when :int
      ok = self.GC_set_empty_vector_of_int
    when :real
      ok = self.GC_set_empty_vector_of_real
    else
      ok = self.GC_set_empty_vector_of_string
    end
    self.check_error ok
    # add elements
    vec.each { |var|
      case kind
      when :bool
        ok = self.GC_push_bool(var ? 1 : 0)
      when :int
        # GC_push_long promotes a vector of int to a vector of long
        ok = self.pushInteger var
      when :real
        ok = self.GC_push_real var.to_f
      else
        ok = self.GC_push_string var.to_s
      end
      self.check_error ok
    }
  end

  def self.fromVector(var)
    nelem = var.length
    ok = self.GC_set_vector nelem
    self.check_error ok
    (0..nelem-1).each do |i|
      ok = self.GC_push_vector_position i
      self.check_error ok
      self.GC_from_hash var[i]
      ok = self.GC_pop_head
      self.check_error ok
    end
  end

  def self.fromMixedHash(var)
    ok = self.GC_set_map
    self.check_error ok
    var.each do |k,v|
      ok = self.GC_push_map_position k.to_s
      self.check_error ok
      self.GC_from_hash v
      ok = self.GC_pop_head
      self.check_error ok
    end
  end

  def self.GC_from_hash(var)
    if var.kind_of?(TrueClass) then
      ok = self.GC_set_bool 1
      self.check_error ok
    elsif var.kind_of?(FalseClass) then
      ok = self.GC_set_bool 0
      self.check_error ok
    elsif var.kind_of?(Integer) then
      ok = self.setInteger var
      self.check_error ok
    elsif var.kind_of?(Float) then
      ok = self.GC_set_real var
      self.check_error ok
    elsif var.kind_of?(String) then
      ok = self.GC_set_string var
      self.check_error ok
    elsif var.kind_of?(Symbol) then
      ok = self.GC_set_string var.to_s
      self.check_error ok
    elsif var.kind_of?(Array) then
      if var.length > 0 then
        self.addToVector(var)
      else
        ok = self.GC_set_empty_vector_of_bool
        self.check_error ok
      end
    elsif var.kind_of?(Hash) then
      self.fromMixedHash var
    elsif var.respond_to? :to_hash then
      self.fromMixedHash var.to_hash
    elsif var.respond_to? :[] then
      self.fromMixedHash var
    else
      puts "Found MRB_TT_OBJECT: ";
    end
  end

  class GenericContainer
    attr_reader :id

    # The finalizer must not close over `self` (a proc created here would keep
    # the object alive forever): it is built by a class method from the id only.
    def self.finalizer(id)
      proc { ::GenericContainer.GC_delete id }
    end

    def initialize
      @id = self.__id__.to_s
      ::GenericContainer.GC_new @id
      ObjectSpace.define_finalizer(self, self.class.finalizer(@id))
    end

    def fill_for_test
      ::GenericContainer.GC_fill_for_test @id
    end

    def load(data)
      select_me
      ::GenericContainer.GC_from_hash data
    end

    # Make this container the active one and bring the head back to its root
    # (an earlier failure may have left the head inside a nested element).
    def select_me
      ok = ::GenericContainer.GC_select @id
      ::GenericContainer.check_error ok
      ok = ::GenericContainer.GC_reset_head
      ::GenericContainer.check_error ok
    end
    private :select_me

    def get_pointer
      return ::GenericContainer.GC_mem_ptr @id
    end

    def get_data
      select_me
      return ::GenericContainer.GC_to_hash
    end

    def dump
      select_me
      ::GenericContainer.GC_dump
    end

    alias print dump

  end

end

