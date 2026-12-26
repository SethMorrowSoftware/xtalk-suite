/*
 * serial_linux_termios2.c
 * ----------------------------------------------------------------------------
 * Linux only: a speed that has no B constant (250000 for DMX, 31250 for
 * MIDI, 74880 for an ESP8266's boot messages), by the kernel's termios2 and
 * its BOTHER flag.
 *
 * It is a file of its own because the kernel's <asm/termbits.h>, which has
 * struct termios2, and the C library's <termios.h> each define struct
 * termios and cannot be included together. So this file includes the
 * kernel's and declares ioctl itself (<sys/ioctl.h> would bring the C
 * library's in), and serial_posix.c includes the library's.
 *
 * A C library from 2025 on takes any number as a speed by itself. The
 * libraries this is built against for release are older than that, and the
 * two ioctls below are the same on every kernel since 2.6.20.
 * ----------------------------------------------------------------------------
 */
#if defined(__linux__)

#include <asm/ioctls.h>
#include <asm/termbits.h>

extern int ioctl(int fd, unsigned long request, ...);

/* 1 if the device took the speed. */
int srxi_linux_set_speed(int fd, int baud)
{
    struct termios2 tio;
    if (baud <= 0) return 0;
    if (ioctl(fd, TCGETS2, &tio) != 0) return 0;
    tio.c_cflag &= ~(tcflag_t)(CBAUD | (CBAUD << IBSHIFT));
    tio.c_cflag |= BOTHER;
    tio.c_ispeed = (speed_t)baud;
    tio.c_ospeed = (speed_t)baud;
    return ioctl(fd, TCSETS2, &tio) == 0;
}

/* The speed the device is set to, in baud, or 0 if the kernel will not say. */
int srxi_linux_get_speed(int fd)
{
    struct termios2 tio;
    if (ioctl(fd, TCGETS2, &tio) != 0) return 0;
    return (int)tio.c_ospeed;
}

#else
/* ISO C does not allow an empty translation unit. */
typedef int srxi_linux_termios2_unused;
#endif
