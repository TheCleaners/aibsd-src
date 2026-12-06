/* */
#include <stdlib.h>

int main(int argc, char** argv)
{
  (void)argv;
#ifndef setenv
  return ((int*)(&setenv))[argc];
#else
  (void)argc;
  return 0;
#endif
}
