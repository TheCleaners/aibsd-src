/* */
#include <pthread.h>

int main(int argc, char** argv)
{
  (void)argv;
#ifndef pthread_getname_np
  return ((int*)(&pthread_getname_np))[argc];
#else
  (void)argc;
  return 0;
#endif
}
