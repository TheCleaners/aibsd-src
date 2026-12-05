/* */
#include <sys/auxv.h>

int main(int argc, char** argv)
{
  (void)argv;
#ifndef getauxval
  return ((int*)(&getauxval))[argc];
#else
  (void)argc;
  return 0;
#endif
}
