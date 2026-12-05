/* */
#include <signal.h>

int main(int argc, char** argv)
{
  (void)argv;
#ifndef sigaltstack
  return ((int*)(&sigaltstack))[argc];
#else
  (void)argc;
  return 0;
#endif
}
