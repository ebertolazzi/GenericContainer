#include "GenericContainer.hh"

using namespace std;
using namespace GC;

int main()
{
  cout << "\n\n\n"
       << "***********************\n"
       << "      example N.3      \n"
       << "***********************\n\n";

  // Using complex data

  try
  {
    GenericContainer gc;
    cout << "STEP1 gc: ";
    gc.info( cout );

    gc.set_vector();
    cout << "STEP2 gc: ";
    gc.info( cout );

    GC::vector_type & v = gc.get_vector();
    v.resize( 10 );
    cout << "STEP3 gc: ";
    gc.info( cout );

    // access using vector
    v[0] = 1;
    v[1] = 1.2;
    v[2] = true;
    v[3] = "pippo";

    // or using overloading
    gc[4] = 1;
    gc[5] = 1.2;
    gc[6] = true;
    gc[7] = "pippo";

    cout << "STEP4 gc:\n";
    gc.info( cout );
    gc.dump( cout );

    // issue an error!
    gc( 15 ) = 1.2;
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
