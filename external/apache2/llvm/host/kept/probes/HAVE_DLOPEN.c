/* */
#include <dlfcn.h>

int main(int argc, char** argv)
{
  (void)argv;
#ifndef dlopen
  return ((int*)(&dlopen))[argc];
#else
  (void)argc;
  return 0;
#endif
}
