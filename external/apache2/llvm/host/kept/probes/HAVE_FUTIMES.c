/* */
#include <sys/time.h>

int main(int argc, char** argv)
{
  (void)argv;
#ifndef futimes
  return ((int*)(&futimes))[argc];
#else
  (void)argc;
  return 0;
#endif
}
