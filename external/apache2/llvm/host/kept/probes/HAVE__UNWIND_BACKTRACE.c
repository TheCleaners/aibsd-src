/* */
#include <unwind.h>

int main(int argc, char** argv)
{
  (void)argv;
#ifndef _Unwind_Backtrace
  return ((int*)(&_Unwind_Backtrace))[argc];
#else
  (void)argc;
  return 0;
#endif
}
