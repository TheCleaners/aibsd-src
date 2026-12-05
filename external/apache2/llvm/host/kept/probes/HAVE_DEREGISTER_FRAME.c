/* */
#include <llvm/cmake/unwind.h>

int main(int argc, char** argv)
{
  (void)argv;
#ifndef __deregister_frame
  return ((int*)(&__deregister_frame))[argc];
#else
  (void)argc;
  return 0;
#endif
}
