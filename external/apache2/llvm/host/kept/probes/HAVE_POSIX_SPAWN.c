/* */
#include <spawn.h>

int main(int argc, char** argv)
{
  (void)argv;
#ifndef posix_spawn
  return ((int*)(&posix_spawn))[argc];
#else
  (void)argc;
  return 0;
#endif
}
