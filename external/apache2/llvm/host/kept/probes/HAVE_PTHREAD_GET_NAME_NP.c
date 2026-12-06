/* */
#include <pthread.h>
#include <pthread_np.h>

int main(int argc, char** argv)
{
  (void)argv;
#ifndef pthread_get_name_np
  return ((int*)(&pthread_get_name_np))[argc];
#else
  (void)argc;
  return 0;
#endif
}
