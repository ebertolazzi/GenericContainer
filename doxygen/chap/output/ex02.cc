#include "GenericContainer.hh"

using namespace std;
using namespace GC;

int main()
{
  cout << "\n\n\n"
       << "***********************\n"
       << "      example N.2      \n"
       << "***********************\n\n";

  // Simple example using simple data
  GenericContainer gc1, gc2, gc3, gc4, gc5;

  cout << "GenericContainer simple usage\n";
  cout << "gc1: ";
  gc1.info( cout );
  cout << "gc2: ";
  gc2.info( cout );
  cout << "gc3: ";
  gc3.info( cout );
  cout << "gc4: ";
  gc4.info( cout );
  cout << "gc5: ";
  gc5.info( cout );

  gc1 = 1;
  gc2 = 1.2;
  gc3 = true;
  gc4 = "pippo";

  cout << "After initialization\n";
  cout << "gc1: ";
  gc1.info( cout );
  cout << "gc2: ";
  gc2.info( cout );
  cout << "gc3: ";
  gc3.info( cout );
  cout << "gc4: ";
  gc4.info( cout );
  cout << "gc5: ";
  gc5.info( cout );

  cout << "ALL DONE!\n\n\n\n";
}
