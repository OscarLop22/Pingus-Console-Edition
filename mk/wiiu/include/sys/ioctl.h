/* Minimal <sys/ioctl.h> for the Wii U, which has no terminal: only what
   argpp's get_terminal_width() needs. ioctl() always fails, so argpp falls
   back to its default terminal width. */
#ifndef PINGUS_WIIU_SYS_IOCTL_H
#define PINGUS_WIIU_SYS_IOCTL_H

#include <errno.h>

#define TIOCGWINSZ 0x5413

struct winsize
{
  unsigned short ws_row;
  unsigned short ws_col;
  unsigned short ws_xpixel;
  unsigned short ws_ypixel;
};

static inline int ioctl(int fd, unsigned long request, ...)
{
  (void)fd;
  (void)request;
  errno = ENOTTY;
  return -1;
}

#endif
