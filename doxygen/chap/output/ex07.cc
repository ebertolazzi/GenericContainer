#include "GenericContainer.hh"
#include <iostream>
#include <fstream>

using namespace std;

int main()
{
  cout << "\n\n\n"
       << "***********************\n"
       << "      example N.7      \n"
       << "***********************\n\n";

  try
  {
    GC::GenericContainer gc;
    std::string          fname{ "examples/example07_data.txt" };
    ifstream             file( fname );
    if ( file.fail() ) throw std::runtime_error( "file to open file: " + fname );
    gc.read_formatted_data( file, "#", "\t " );
    gc.dump( cout );
    cout << "\n\nData Read:\n";
    gc.write_formatted_data( cout, '\t' );
  }
  catch ( std::exception & exc )
  {
    cout << exc.what() << '\n';
  }
  catch ( ... )
  {
    cout << "Unknonwn error\n";
  }

  cout << "ALL DONE!\n\n\n\n";
}
