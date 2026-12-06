/* */
#include <dlfcn.h>

int main(int argc, char** argv)
{
  (void)argv;
#ifndef dladdr
  return ((int*)(&dladdr))[argc];
#else
  (void)argc;
  return 0;
#endif
}
