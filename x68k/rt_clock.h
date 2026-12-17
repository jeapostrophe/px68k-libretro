/* retro-trainer's clock: the clock the emulated X68000 reads, set by the frontend.

   libretro hands a core no clock, so the RP5C15 (rtc.c) read the host's, and a run that reads the
   date plays another game on another day. A frontend calls the exported `rt_clock_set`
   (libretro.c) with the wall clock the machine is to read: seconds since 1970-01-01 00:00:00 of
   its civil time, with no zone, so gmtime() of it is the broken-down time the machine sees. It
   stands until the next call and does not move by itself: the RP5C15 is asked the time at every
   read, so it reads that instant each time. RT_CLOCK_HOST, the value before any call, gives the
   host's clock back. The same hook as retro-trainer's FBNeo fork (its src/burn/rt_clock.h). */
#ifndef RT_CLOCK_H
#define RT_CLOCK_H

#include <stdint.h>

#define RT_CLOCK_HOST INT64_MIN

extern int64_t rt_clock_wall;

#endif
