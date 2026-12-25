/*--------------------------------------------------------------------------*\
 |                                                                          |
 |  Copyright (C) 2021                                                      |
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
/*!

 \example example16.cc

 */
#include "GenericContainer/GenericContainerInterface_json.hh"
#include <iostream>
#include <string>
#include <chrono>
#include <fstream>
#include <filesystem>

#ifndef DOXYGEN_SHOULD_SKIP_THIS

using namespace GC;
using namespace std;

int
// main( int argc, const char * argv[] ) {
main()
{
  // Definizione dei tipi di tempo
  using std::chrono::duration_cast;
  using std::chrono::high_resolution_clock;
  using std::chrono::milliseconds;


  cout << "\n\n\n"
       << "***********************\n"
       << "      example N.16     \n"
       << "***********************\n\n";

  GenericContainer gc1;
  GenericContainer gc2;

  // The YAML files produced here go to the system temporary folder: the
  // example must not overwrite the fixtures tracked in examples/.
  std::filesystem::path const tmp     = std::filesystem::temp_directory_path();
  std::string const           out_yml = ( tmp / "gc_example16_test.yml" ).string();
  std::string const           out2    = ( tmp / "gc_example16_test2.yml" ).string();

  std::cout << "READ JSON\n";
  {
    ifstream file( "examples/test.json" );
    gc1.from_json( file );
    file.close();
  }
  std::cout << "WRITE YAML\n";
  {
    ofstream file( out_yml );
    gc1.to_yaml( file );
    file.close();
  }
  std::cout << "READ YAML\n";
  {
    ifstream file( out_yml );
    gc2.from_yaml( file );
    file.close();
  }
  std::cout << "WRITE YAML\n";
  {
    ofstream file( out2 );
    gc2.to_yaml( file );
    file.close();
  }
  std::cout << "READ YAML\n";
  {
    ifstream file( "examples/test3.yml" );
    gc2.from_yaml( file );
    file.close();
  }

  // std::cout << "GC1\n";
  // gc1.print(cout);
  // std::cout << "GC2\n";
  // gc2.print(cout);

  cout << "\n\nAll done Folks!\n\n";
  return 0;
}

#endif
