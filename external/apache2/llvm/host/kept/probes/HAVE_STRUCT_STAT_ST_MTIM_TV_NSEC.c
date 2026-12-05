
#include <sys/types.h>
#include <sys/stat.h>

int main(void)
{
  (void)sizeof(((struct stat *)0)->st_mtim.tv_nsec);
  return 0;
}

