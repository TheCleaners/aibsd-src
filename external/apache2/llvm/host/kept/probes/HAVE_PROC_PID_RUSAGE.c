/* */
#include <libproc.h>

int main(int argc, char** argv)
{
  (void)argv;
#ifndef proc_pid_rusage
  return ((int*)(&proc_pid_rusage))[argc];
#else
  (void)argc;
  return 0;
#endif
}
