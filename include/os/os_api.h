#ifndef OS_API_H
#define OS_API_H

/*
 * Operating System domain aggregate header.
 * Covers: system/common & interrupt/hardware primitives, memory management,
 * threads, timers, semaphores/mutexes, events/message queues, DFS/POSIX files,
 * standard C library, and ELF loader management (app_elf.h).
 *
 * All external declarations in the included headers match the interfaces
 * exported by the matching firmware build.
 */

#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <time.h>
#include <sys/time.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <dirent.h>

#include "rtthread.h"
#include "rthw.h"
#include "rtm.h"
#include "rtklibc.h"
#include "app_elf.h"

#endif /* OS_API_H */
