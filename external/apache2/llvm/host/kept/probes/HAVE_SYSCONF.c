/* */
#include <unistd.h>

int main(int argc, char** argv)
{
  (void)argv;
#ifndef sysconf
  return ((int*)(&sysconf))[argc];
#else
  (void)argc;
  return 0;
#endif
}
