/* */
#include <malloc.h>

int main(int argc, char** argv)
{
  (void)argv;
#ifndef mallinfo2
  return ((int*)(&mallinfo2))[argc];
#else
  (void)argc;
  return 0;
#endif
}
