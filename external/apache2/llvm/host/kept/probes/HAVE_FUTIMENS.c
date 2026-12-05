/* */
#include <sys/stat.h>

int main(int argc, char** argv)
{
  (void)argv;
#ifndef futimens
  return ((int*)(&futimens))[argc];
#else
  (void)argc;
  return 0;
#endif
}
