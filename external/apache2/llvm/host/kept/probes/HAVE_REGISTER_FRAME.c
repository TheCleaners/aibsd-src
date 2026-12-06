/* */
#include <llvm/cmake/unwind.h>

int main(int argc, char** argv)
{
  (void)argv;
#ifndef __register_frame
  return ((int*)(&__register_frame))[argc];
#else
  (void)argc;
  return 0;
#endif
}
