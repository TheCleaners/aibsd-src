/* */
#include <unistd.h>

int main(int argc, char** argv)
{
  (void)argv;
#ifndef isatty
  return ((int*)(&isatty))[argc];
#else
  (void)argc;
  return 0;
#endif
}
