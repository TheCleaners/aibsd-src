/* */
#include <unistd.h>

int main(int argc, char** argv)
{
  (void)argv;
#ifndef sbrk
  return ((int*)(&sbrk))[argc];
#else
  (void)argc;
  return 0;
#endif
}
