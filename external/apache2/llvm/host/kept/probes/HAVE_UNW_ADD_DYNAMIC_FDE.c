/* */
#include <llvm/cmake/unwind.h>

int main(int argc, char** argv)
{
  (void)argv;
#ifndef __unw_add_dynamic_fde
  return ((int*)(&__unw_add_dynamic_fde))[argc];
#else
  (void)argc;
  return 0;
#endif
}
