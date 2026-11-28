#include "kernel/types.h"
#include "kernel/stat.h"
#include "kernel/fcntl.h"
#include "user/user.h"

static char hex[] = "0123456789abcdef";

int main(int argc, char *argv[])
{
  unsigned char buf[512];

  if (argc != 3) {
    fprintf(2, "usage: hexdump N file\n");
    exit(1);
  }
  int n = atoi(argv[1]);
  if (n <= 0 || n > sizeof(buf)) {
    fprintf(2, "hexdump: bad N\n");
    exit(1);
  }
  int fd = open(argv[2], O_RDONLY);
  if (fd < 0) {
    fprintf(2, "hexdump: cannot open %s\n", argv[2]);
    exit(1);
  }
  int r = read(fd, buf, n);
  if (r < 0) {
    printf("Read error\n");
    close(fd);
    exit(1);
  }
  for (int i = 0; i < r; i++) {
    printf("%c%c", hex[buf[i] >> 4], hex[buf[i] & 0xf]);
    if (i < r - 1)
      printf(" ");
  }
  if (r > 0)
    printf("\n");
  close(fd);
  exit(0);
}