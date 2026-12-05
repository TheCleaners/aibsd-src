/* */
#include <malloc.h>

int main(int argc, char** argv)
{
  (void)argv;
#ifndef mallinfo
  return ((int*)(&mallinfo))[argc];
#else
  (void)argc;
  return 0;
#endif
}
