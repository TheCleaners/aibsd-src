/* */
#include <fenv.h>

int main(int argc, char** argv)
{
  (void)argv;
#ifndef FE_INEXACT
  return ((int*)(&FE_INEXACT))[argc];
#else
  (void)argc;
  return 0;
#endif
}
