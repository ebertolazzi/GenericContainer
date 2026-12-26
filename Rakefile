# frozen_string_literal: true

require 'fileutils'
require 'rake/clean'
require 'rbconfig'
require 'shellwords'

PROJECT_ROOT = File.expand_path(__dir__)
BUILD_DIR    = File.join(PROJECT_ROOT, 'build')
INSTALL_DIR  = File.join(PROJECT_ROOT, 'lib')
BIN_DIR      = File.join(PROJECT_ROOT, 'bin')
ASAN_DIR     = File.join(PROJECT_ROOT, 'build-asan')
DOC_DIR      = File.join(PROJECT_ROOT, 'doc_generate')
DOC_BUILD_DIR = File.join(DOC_DIR, 'build')
DOC_HTML_DIR = File.join(DOC_BUILD_DIR, 'html')
DOC_SITE_DIR = File.join(PROJECT_ROOT, 'docs')
YELLOW       = "\e[33m"
RESET        = "\e[0m"

# Build switches. Override from the command line, for example:
#   rake build BUILD_TYPE=Debug SHARED=1
BUILD_TYPE = ENV.fetch('BUILD_TYPE', 'Release')
BUILD_SHARED_LIBS = ENV.fetch('SHARED', '0').match?(/\A(1|on|true|yes)\z/i)

# Backend switches. Set any of these to 0/off/false/no to skip the backend.
# NETWORK_FETCH defaults to enabled because a backend whose sibling checkout
# is on a different branch must fall back to its pinned FetchContent version.
def enabled_env?(name, default: true)
  value = ENV.fetch(name, default ? 'ON' : 'OFF')
  value.match?(/\A(1|on|true|yes)\z/i)
end

ENABLE_JSON = enabled_env?('JSON')
ENABLE_YAML = enabled_env?('YAML')
ENABLE_TOML = enabled_env?('TOML')
ENABLE_LUA  = enabled_env?('LUA')
ENABLE_EXAMPLES = enabled_env?('EXAMPLES', default: false)
ALLOW_NETWORK_FETCH = enabled_env?('NETWORK_FETCH')

CLEAN.clear_exclude.exclude { |fn| fn.pathmap('%f').casecmp('core').zero? }
CLEAN.include('**/*.o', '**/*.obj')
CLOBBER.include(BUILD_DIR)

abort "Unsupported platform: #{RbConfig::CONFIG['host_os']}" unless RbConfig::CONFIG['host_os'].match?(/darwin|linux|cygwin|mingw|msys|mswin|windows/i)

def cmake_bool(value)
  value ? 'ON' : 'OFF'
end


def command_string(*cmd)
  cmd.flatten.map { |part| Shellwords.escape(part.to_s) }.join(' ')
end


def sh_echo(*cmd, chdir: nil)
  rendered = command_string(*cmd)
  rendered = "cd #{Shellwords.escape(chdir)} && #{rendered}" if chdir
  puts "#{YELLOW}#{rendered}#{RESET}"
  return sh(*cmd) if chdir.nil?

  Dir.chdir(chdir) { sh(*cmd) }
end


def cmake_build_parallel_args
  processors = begin
    require 'etc'
    Etc.respond_to?(:nprocessors) ? Etc.nprocessors : nil
  rescue LoadError
    nil
  end

  # Cap the job count: an over-subscribed C++20 build is a classic source of
  # compiler crashes. PINS_MAX_CORE overrides the default cap of 16.
  cap = ENV['PINS_MAX_CORE'].to_i
  cap = 16 if cap <= 0
  processors = [processors.to_i, cap].min if processors.to_i.positive?

  processors.to_i.positive? ? ['--parallel', processors.to_s] : ['--parallel']
end


def configure_args(build_testing: false, build_examples: false, build_dir: BUILD_DIR, build_type: BUILD_TYPE)
  [
    'cmake',
    '-S', PROJECT_ROOT,
    '-B', build_dir,
    "-DCMAKE_BUILD_TYPE=#{build_type}",
    "-DBUILD_SHARED_LIBS=#{cmake_bool(BUILD_SHARED_LIBS)}",
    "-DBUILD_TESTING=#{cmake_bool(build_testing)}",
    "-DGENERIC_CONTAINER_BUILD_EXAMPLES=#{cmake_bool(build_examples)}",
    "-DGENERIC_CONTAINER_ENABLE_JSON=#{cmake_bool(ENABLE_JSON)}",
    "-DGENERIC_CONTAINER_ENABLE_YAML=#{cmake_bool(ENABLE_YAML)}",
    "-DGENERIC_CONTAINER_ENABLE_TOML=#{cmake_bool(ENABLE_TOML)}",
    "-DGENERIC_CONTAINER_ENABLE_LUA=#{cmake_bool(ENABLE_LUA)}",
    "-DGENERIC_CONTAINER_ALLOW_NETWORK_FETCH=#{cmake_bool(ALLOW_NETWORK_FETCH)}"
  ]
end


desc 'Configure the CMake build tree without tests or examples'
task :configure do
  FileUtils.mkdir_p(BUILD_DIR)
  sh_echo(*configure_args(build_testing: false, build_examples: false))
end

desc 'Configure the CMake build tree with unit tests enabled'
task :configure_tests do
  FileUtils.mkdir_p(BUILD_DIR)
  sh_echo(*configure_args(build_testing: true, build_examples: ENABLE_EXAMPLES))
end

desc 'Build GenericContainer'
task build: :configure do
  sh_echo('cmake', '--build', BUILD_DIR, '--config', BUILD_TYPE, *cmake_build_parallel_args)
  sh_echo('cmake', '--install', BUILD_DIR, '--config', BUILD_TYPE, '--prefix', INSTALL_DIR)
end

desc 'Build and run unit tests from the tests/ directory through CTest'
task tests: :configure_tests do
  sh_echo('cmake', '--build', BUILD_DIR, '--config', BUILD_TYPE, '--target', 'gc_unit_tests', *cmake_build_parallel_args)
  sh_echo('ctest', '--test-dir', BUILD_DIR, '--build-config', BUILD_TYPE, '--output-on-failure', '-L', 'unit')
end

desc 'Alias for tests'
task test: :tests

desc 'Configure with unit tests and examples enabled'
task :configure_all do
  FileUtils.mkdir_p(BUILD_DIR)
  sh_echo(*configure_args(build_testing: true, build_examples: true))
end

desc 'Build the programs in examples/ (into bin/) and run them through CTest'
task examples: :configure_all do
  sh_echo('cmake', '--build', BUILD_DIR, '--config', BUILD_TYPE, *cmake_build_parallel_args)
  sh_echo('ctest', '--test-dir', BUILD_DIR, '--build-config', BUILD_TYPE, '--output-on-failure', '-L', 'examples')
end

desc 'Build and run the examples (same as examples)'
task run: :examples

desc 'Build everything and run the whole CTest suite (unit tests and examples)'
task check: :configure_all do
  sh_echo('cmake', '--build', BUILD_DIR, '--config', BUILD_TYPE, *cmake_build_parallel_args)
  sh_echo('ctest', '--test-dir', BUILD_DIR, '--build-config', BUILD_TYPE, '--output-on-failure')
end

desc 'Debug build with AddressSanitizer + UndefinedBehaviorSanitizer in build-asan/, then run the unit tests'
task :asan do
  flags = '-fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=undefined'
  args  = configure_args(build_testing: true, build_examples: false, build_dir: ASAN_DIR, build_type: 'Debug')
  args += ["-DCMAKE_CXX_FLAGS=#{flags}", "-DCMAKE_C_FLAGS=#{flags}",
           "-DCMAKE_EXE_LINKER_FLAGS=-fsanitize=address,undefined"]
  # A universal (fat) binary cannot be built with sanitizers.
  args += ['-DUTILS_BUILD_FAT=OFF'] if RbConfig::CONFIG['host_os'].match?(/darwin/i)
  FileUtils.mkdir_p(ASAN_DIR)
  sh_echo(*args)
  sh_echo('cmake', '--build', ASAN_DIR, '--config', 'Debug', '--target', 'gc_unit_tests', *cmake_build_parallel_args)
  ENV['ASAN_OPTIONS'] ||= 'detect_leaks=0'
  sh_echo('ctest', '--test-dir', ASAN_DIR, '--build-config', 'Debug', '--output-on-failure', '-L', 'unit')
end

desc 'Run everything: Release build with unit tests and examples (check), then the sanitizer build (asan)'
task :test_all do
  Rake::Task[:check].invoke
  Rake::Task[:asan].invoke
  puts "#{YELLOW}test_all: Release (unit + examples) and ASan/UBSan (unit) passed#{RESET}"
end

desc 'Install headers, libraries and the CMake package (PREFIX=<dir>, default lib/)'
task install: :configure do
  prefix = ENV.fetch('PREFIX', INSTALL_DIR)
  sh_echo('cmake', '--build', BUILD_DIR, '--config', BUILD_TYPE, *cmake_build_parallel_args)
  sh_echo('cmake', '--install', BUILD_DIR, '--config', BUILD_TYPE, '--prefix', prefix)
end

# ---------------------------------------------------------------------------
# Documentation (doc_generate/: Doxygen -> doxysphinx -> Sphinx, see
# doc_generate/README-DOC.md). The tools come from the conda environment
# `doxygen-doc` (doc_generate/doxygen-doc-env.yml); DOC_CONDA_ENV overrides its
# name. If doxysphinx is already on PATH (environment active) it is used
# directly.
# ---------------------------------------------------------------------------

def tool_on_path?(name)
  ENV.fetch('PATH', '').split(File::PATH_SEPARATOR).any? do |dir|
    exe = File.join(dir, name)
    File.file?(exe) && File.executable?(exe)
  end
end

def doc_make_command
  make = ['make', 'html', "BUILD_DIR=#{DOC_BUILD_DIR}"]
  return make if tool_on_path?('doxysphinx')

  conda = ENV['CONDA_EXE']
  conda = 'conda' if conda.nil? || conda.empty?
  env   = ENV.fetch('DOC_CONDA_ENV', 'doxygen-doc')
  [conda, 'run', '--no-capture-output', '-n', env, *make]
end

desc 'Build the documentation (Doxygen + doxysphinx + Sphinx) in doc_generate/build/html'
task :doc do
  abort 'doxygen not found: install it (e.g. brew install doxygen) and retry' unless tool_on_path?('doxygen')
  sh_echo(*doc_make_command, chdir: DOC_DIR)
  index = File.join(DOC_HTML_DIR, 'index.html')
  abort "Sphinx produced no #{index}" unless File.exist?(index)
  log = File.join(DOC_DIR, 'doxygen_warnings.log')
  n = File.exist?(log) ? File.readlines(log).count { |l| l.include?('warning:') } : 0
  puts "doxygen_warnings.log: #{n} warning(s)"
  puts "Documentation: #{index}"
end

desc 'Rebuild and run the examples, then refresh the Examples chapter of the manual'
task doc_examples: :examples do
  sh_echo('python3', 'update_examples.py', '--bin', BIN_DIR, chdir: DOC_DIR)
end

desc 'Build the documentation and copy it into docs/ (the published site)'
task doc_install: :doc do
  FileUtils.mkdir_p(DOC_SITE_DIR)
  # replace the old site, keeping .nojekyll (needed by GitHub Pages)
  Dir.children(DOC_SITE_DIR).each do |entry|
    next if entry == '.nojekyll'

    FileUtils.rm_rf(File.join(DOC_SITE_DIR, entry))
  end
  FileUtils.cp_r(File.join(DOC_HTML_DIR, '.'), DOC_SITE_DIR)
  FileUtils.touch(File.join(DOC_SITE_DIR, '.nojekyll'))
  puts "Site updated: #{DOC_SITE_DIR}"
end

desc 'Open the generated documentation in the default browser'
task :doc_open do
  index = File.join(DOC_HTML_DIR, 'index.html')
  Rake::Task[:doc].invoke unless File.exist?(index)
  opener = case RbConfig::CONFIG['host_os']
           when /darwin/i then 'open'
           when /mswin|mingw|cygwin|windows/i then 'start'
           else 'xdg-open'
           end
  sh_echo(opener, index)
end

desc 'Remove the generated documentation in doc_generate/ (docs/ is left alone)'
task :doc_clean do
  %w[build doxygen].each { |d| FileUtils.rm_rf(File.join(DOC_DIR, d)) }
  FileUtils.rm_f(File.join(DOC_DIR, 'doxygen_warnings.log'))
end

desc 'Build source/binary packages with CPack'
task cpack: :build do
  sh_echo('cmake', '--build', BUILD_DIR, '--config', BUILD_TYPE, '--target', 'package')
end

desc 'Remove generated build artifacts (build/, build-asan/, lib/, bin/)'
task :clean do
  FileUtils.rm_rf(BUILD_DIR)
  FileUtils.rm_rf(ASAN_DIR)
  FileUtils.rm_rf(INSTALL_DIR)
  FileUtils.rm_rf(BIN_DIR)
end

task default: :build
