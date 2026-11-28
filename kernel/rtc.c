#include "types.h"
#include "param.h"
#include "spinlock.h"
#include "riscv.h"
#include "sleeplock.h"
#include "fs.h"
#include "file.h"
#include "memlayout.h"
#include "defs.h"

static struct spinlock rtc_lock;

#define RTC_REG(off) (*(volatile uint32 *)(RTC0 + (off)))

static uint64
rtc_gettime(void)
{
  uint32 low, high;

  acquire(&rtc_lock);
  low = RTC_REG(RTC_TIME_LOW);
  high = RTC_REG(RTC_TIME_HIGH);
  release(&rtc_lock);

  return ((uint64)high << 32) | low;
}

static int
rtc_read(int user_dst, uint64 dst, int n, short minor)
{
  if (minor != 0 || n != sizeof(uint64))
    return -1;

  uint64 time = rtc_gettime();
  if (either_copyout(user_dst, dst, &time, sizeof(time)) < 0)
    return -1;
  return sizeof(uint64);
}

static int
rtc_write(int user_src, uint64 src, int n, short minor)
{
  return -1;
}

void
rtcinit(void)
{
  initlock(&rtc_lock, "rtc");
  devsw[RTC_MAJOR].read = rtc_read;
  devsw[RTC_MAJOR].write = rtc_write;
}