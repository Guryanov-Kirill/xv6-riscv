#include "types.h"
#include "param.h"
#include "spinlock.h"
#include "riscv.h"
#include "sleeplock.h"
#include "fs.h"
#include "file.h"
#include "defs.h"

static struct {
  struct spinlock lock;
  uint64 count;
} nullstat;

int pseudoread(int user_dst, uint64 dst, int n, short minor)
{
  if (minor == NULL_MINOR) {
    return 0;
  }

  if (minor == ZERO_MINOR) {
    char z = 0;
    for (int i = 0; i < n; i++) {
      if (either_copyout(user_dst, dst + i, &z, 1) < 0) {
        return -1;
      }
    }
    return n;
  }

  if (minor == NULLSTAT_MINOR) {
    if (n != sizeof(uint64)) {
      return -1;
    }
    acquire(&nullstat.lock);
    uint64 v = nullstat.count;
    release(&nullstat.lock);
    if (either_copyout(user_dst, dst, &v, sizeof(v)) < 0) {
      return -1;
    }
    return sizeof(v);
  }

  return -1;
}

int pseudowrite(int user_src, uint64 src, int n, short minor)
{
  if (minor == NULL_MINOR) {
    return n;
  }

  if (minor == ZERO_MINOR) {
    return -1;
  }

  if (minor == NULLSTAT_MINOR) {
    acquire(&nullstat.lock);
    nullstat.count += n;
    release(&nullstat.lock);
    return n;
  }

  return -1;
}

void pseudoinit(void)
{
  initlock(&nullstat.lock, "nullstat");
  devsw[NULL_MAJOR].read = pseudoread;
  devsw[NULL_MAJOR].write = pseudowrite;
}
