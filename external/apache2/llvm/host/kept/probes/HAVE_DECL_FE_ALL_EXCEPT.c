/* */
#include <fenv.h>

int main(int argc, char** argv)
{
  (void)argv;
#ifndef FE_ALL_EXCEPT
  return ((int*)(&FE_ALL_EXCEPT))[argc];
#else
  (void)argc;
  return 0;
#endif
}
