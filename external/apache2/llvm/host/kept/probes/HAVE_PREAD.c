/* */
#include <unistd.h>

int main(int argc, char** argv)
{
  (void)argv;
#ifndef pread
  return ((int*)(&pread))[argc];
#else
  (void)argc;
  return 0;
#endif
}
