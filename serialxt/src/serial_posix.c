/*
 * serial_posix.c
 * ----------------------------------------------------------------------------
 * The serial ports of Linux and macOS, as serial_internal.h asks for them: a
 * device opened and set, ONE thread per open device that moves bytes between
 * it and the shim's buffers, and the list of the ports the machine has.
 *
 * WHAT THE DEVICE IS ASKED FOR
 *   - opened non-blocking, never as this program's controlling terminal, and
 *     for this program alone (an advisory lock AND TIOCEXCL: two programs on
 *     one port read each other's bytes);
 *   - raw: every byte as it arrived and nothing added. A byte that came with
 *     a framing or parity error is still delivered (INPCK is off, so the
 *     line discipline passes it), and the error is COUNTED where the system
 *     counts it (Linux, TIOCGICOUNT). A break adds no byte (IGNBRK);
 *   - VMIN 1, VTIME 0: a read with nothing waiting says EAGAIN, so a read
 *     that returns 0 can only mean the device is gone;
 *   - HUPCL left as the system has it: by default the last close drops DTR.
 *
 * WHAT THE THREAD DOES. It waits (poll on Linux; select on macOS, whose poll
 * does not do devices) on the device and on a pipe the stack's thread writes
 * to (srxi_native_wake), WITHOUT the lock. It reads and writes with it, for
 * neither waits (take_in says why); Linux it gives only what goes out in the
 * next half second (system_space). It turns breaks on and off, without the
 * lock again, for that may wait (tend_break). About forty times a second it
 * also reads the signal lines, the system's error counts and the two queues:
 * nothing portable announces a change in those.
 *
 * SPEEDS. A speed with a B constant goes through termios. Any other goes by
 * the system's own door: termios2 and BOTHER on Linux (in
 * serial_linux_termios2.c, because the kernel's header and the C library's
 * cannot be included together), IOSSIOSPEED on macOS.
 * ----------------------------------------------------------------------------
 */
#if !defined(_WIN32)

#if defined(__linux__) && !defined(_GNU_SOURCE)
    #define _GNU_SOURCE /* pipe2, CMSPAR, CRTSCTS */
#endif
#if defined(__APPLE__) && !defined(_DARWIN_C_SOURCE)
    #define _DARWIN_C_SOURCE /* CRTSCTS, flock */
#endif

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <termios.h>
#include <unistd.h>

#if defined(__APPLE__)
    #include <CoreFoundation/CoreFoundation.h>
    #include <IOKit/IOBSD.h>
    #include <IOKit/IOKitLib.h>
    #include <IOKit/serial/IOSerialKeys.h>
    #include <IOKit/serial/ioss.h>
    #include <sys/select.h>
#else
    #include <linux/serial.h>
    #include <poll.h>
#endif

#include "serial_internal.h"

#if defined(__linux__)
/* serial_linux_termios2.c */
int srxi_linux_set_speed(int fd, int baud);
int srxi_linux_get_speed(int fd);
#endif

/* How often the thread looks at the lines, the error counts and the queues. */
#define SRX_TICK_US 25000.0

/* How long a close goes on sending what was written before it gives up, and
 * how much later the port's thread has to be done with it (await_thread). */
#define SRX_GOODBYE_US 1000000.0
#define SRX_GRACE_US 250000.0

/* How long after its close a Bluetooth port can be opened again (rest_radio). */
#define SRX_RADIO_REST_US 1000000.0

/* How long a port that has just come may still be on its way to its group (is_new). */
#define SRX_NEW_NODE_US 1000000.0

#define SRX_IN_CHUNK 16384
#define SRX_OUT_CHUNK 4096

/* What Linux is given ahead of the wire, at least (system_space). It says that
 * a device is ready for more once it has fewer than these left. */
#define SRX_AHEAD 256

struct srx_native {
    int fd;
    int wake[2]; /* a pipe: the stack's thread writes a byte, the port's thread wakes */
    pthread_t thread;
    int started;
    int gone; /* the device went away: the port's thread says so as it ends */
    srx_port *port;
    char name[256];
    /* under the lock */
    srx_settings set;   /* what the device was last given */
    int stop;
    int over;       /* the port's thread has nothing more to do with the device */
    unsigned looks; /* how often the stack's thread has read the lines itself */
    /* the port's thread only */
    int breaking; /* it has turned a break on, and not off again */
    unsigned char in[SRX_IN_CHUNK];
    unsigned char out[SRX_OUT_CHUNK];
#if defined(__linux__)
    struct serial_icounter_struct counts;
    int counts_known;
#endif
};

/* ------------------------------------------------------------------------- */
/* words                                                                      */
/* ------------------------------------------------------------------------- */

static int refuse(char *why, size_t size, const char *format, ...)
{
    va_list args;
    if (why != NULL && size > 0) {
        va_start(args, format);
        vsnprintf(why, size, format, args);
        va_end(args);
    }
    return 0;
}

/* The system's reason, in a few words (strerror is not safe on two threads,
 * and its words differ from one system to the next). */
static void system_words(int error, char *into, size_t size)
{
    const char *words = NULL;
    switch (error) {
    case ENOENT:
        words = "there is no such device";
        break;
    case EACCES:
    case EPERM:
        words = "permission denied";
        break;
    case EBUSY:
        words = "the device is busy";
        break;
    case EIO:
        words = "input/output error";
        break;
    case ENXIO:
    case ENODEV:
        words = "the device is not there";
        break;
    case ENOTTY:
        words = "the device does not do that";
        break;
    case EINVAL:
        words = "the device does not take that";
        break;
    case EMFILE:
    case ENFILE:
        words = "too many files are open";
        break;
    case ENOMEM:
        words = "out of memory";
        break;
    /* a Bluetooth port is a connection, and fails as one */
    case EHOSTUNREACH:
    case EHOSTDOWN:
    case ENETUNREACH:
    case ENETDOWN:
        words = "the device could not be reached";
        break;
    case ETIMEDOUT:
        words = "the device did not answer";
        break;
    case ECONNREFUSED:
        words = "the device refused the connection";
        break;
    default:
        break;
    }
    if (words != NULL) snprintf(into, size, "%s", words);
    else snprintf(into, size, "system error %d", error);
}

const char *srxi_native_name(void)
{
#if defined(__APPLE__)
    return "macOS";
#else
    return "Linux";
#endif
}

int srxi_native_canonical(const char *name, char *canonical, size_t size, char *why, size_t why_size)
{
    char path[PATH_MAX], real[PATH_MAX];
    int n;
    if (name[0] == '/') n = snprintf(path, sizeof path, "%s", name);
    else n = snprintf(path, sizeof path, "/dev/%s", name);
    if (n < 0 || (size_t)n >= sizeof path || (size_t)n >= size) return refuse(why, why_size, "that port name is too long");
    /* One device, one name: a link (/dev/serial/by-id/...) is the port it
     * points at. A name that does not resolve stays as typed, and opening
     * it says what is wrong with it. */
    if (realpath(path, real) != NULL && strlen(real) < size) snprintf(canonical, size, "%s", real);
    else snprintf(canonical, size, "%s", path);
    return 1;
}

/* ------------------------------------------------------------------------- */
/* settings                                                                   */
/* ------------------------------------------------------------------------- */

static int standard_speed(int baud, speed_t *speed)
{
    switch (baud) {
    case 50:
        *speed = B50;
        return 1;
    case 75:
        *speed = B75;
        return 1;
    case 110:
        *speed = B110;
        return 1;
    case 134:
        *speed = B134;
        return 1;
    case 150:
        *speed = B150;
        return 1;
    case 200:
        *speed = B200;
        return 1;
    case 300:
        *speed = B300;
        return 1;
    case 600:
        *speed = B600;
        return 1;
    case 1200:
        *speed = B1200;
        return 1;
    case 1800:
        *speed = B1800;
        return 1;
    case 2400:
        *speed = B2400;
        return 1;
    case 4800:
        *speed = B4800;
        return 1;
    case 9600:
        *speed = B9600;
        return 1;
    case 19200:
        *speed = B19200;
        return 1;
    case 38400:
        *speed = B38400;
        return 1;
#if defined(B57600)
    case 57600:
        *speed = B57600;
        return 1;
#endif
#if defined(B115200)
    case 115200:
        *speed = B115200;
        return 1;
#endif
#if defined(B230400)
    case 230400:
        *speed = B230400;
        return 1;
#endif
#if defined(__linux__)
    case 460800:
        *speed = B460800;
        return 1;
    case 500000:
        *speed = B500000;
        return 1;
    case 576000:
        *speed = B576000;
        return 1;
    case 921600:
        *speed = B921600;
        return 1;
    case 1000000:
        *speed = B1000000;
        return 1;
    case 1152000:
        *speed = B1152000;
        return 1;
    case 1500000:
        *speed = B1500000;
        return 1;
    case 2000000:
        *speed = B2000000;
        return 1;
    case 2500000:
        *speed = B2500000;
        return 1;
    case 3000000:
        *speed = B3000000;
        return 1;
    case 3500000:
        *speed = B3500000;
        return 1;
    case 4000000:
        *speed = B4000000;
        return 1;
#endif
    default:
        return 0;
    }
}

/* The c_cflag bits that say how a byte is framed and held off. */
#if defined(CMSPAR)
    #define SRX_FORMAT_BITS ((tcflag_t)(CSIZE | PARENB | PARODD | CSTOPB | CRTSCTS | CMSPAR))
#else
    #define SRX_FORMAT_BITS ((tcflag_t)(CSIZE | PARENB | PARODD | CSTOPB | CRTSCTS))
#endif

static const char *parity_word(int parity)
{
    switch (parity) {
    case SRX_PARITY_ODD:
        return "odd";
    case SRX_PARITY_EVEN:
        return "even";
    case SRX_PARITY_MARK:
        return "mark";
    case SRX_PARITY_SPACE:
        return "space";
    default:
        return "no";
    }
}

/* A speed that has no B constant, by the system's own door. */
static int set_custom_speed(int fd, int baud)
{
#if defined(__APPLE__)
    speed_t speed = (speed_t)baud;
    return ioctl(fd, IOSSIOSPEED, &speed) != -1;
#else
    return srxi_linux_set_speed(fd, baud);
#endif
}

/* Puts the device back as it was, after it refused something. */
static void put_back(int fd, const struct termios *old, const srx_settings *before)
{
    struct termios back = *old;
    speed_t speed;
    int custom = before != NULL && !standard_speed(before->baud, &speed);
#if defined(__APPLE__)
    /* macOS does not take its own answer: the settings of a port that has a
     * speed of its own name that speed, and tcsetattr refuses them whole */
    if (custom) {
        cfsetispeed(&back, B9600);
        cfsetospeed(&back, B9600);
    }
#endif
    tcsetattr(fd, TCSANOW, &back);
    if (custom) set_custom_speed(fd, before->baud);
}

/* Gives the device its settings. `before` is what it had (NULL when it has
 * just been opened): a device that refuses keeps those. */
static int apply_settings(int fd, const srx_settings *want, const srx_settings *before, char *why, size_t why_size)
{
    struct termios old, tio, got;
    speed_t speed = B9600;
    char words[64];
    int standard;

    if (tcgetattr(fd, &old) != 0) {
        system_words(errno, words, sizeof words);
        return refuse(why, why_size, "the system would not give the port's settings (%s)", words);
    }
    tio = old;
    tio.c_iflag &= (tcflag_t) ~(BRKINT | PARMRK | INPCK | ISTRIP | INLCR | IGNCR | ICRNL | IXON | IXOFF | IXANY);
#if defined(IUCLC)
    tio.c_iflag &= (tcflag_t)~IUCLC;
#endif
#if defined(IMAXBEL)
    tio.c_iflag &= (tcflag_t)~IMAXBEL;
#endif
    tio.c_iflag |= IGNBRK;
    tio.c_oflag &= (tcflag_t)~OPOST;
    tio.c_lflag &= (tcflag_t) ~(ICANON | ECHO | ECHOE | ECHOK | ECHONL | ISIG | IEXTEN | TOSTOP);
#if defined(ECHOCTL)
    tio.c_lflag &= (tcflag_t)~ECHOCTL;
#endif
#if defined(ECHOKE)
    tio.c_lflag &= (tcflag_t)~ECHOKE;
#endif
#if defined(ECHOPRT)
    tio.c_lflag &= (tcflag_t)~ECHOPRT;
#endif
    tio.c_cflag &= ~SRX_FORMAT_BITS;
    tio.c_cflag |= (tcflag_t)(CREAD | CLOCAL);
    switch (want->data_bits) {
    case 5:
        tio.c_cflag |= CS5;
        break;
    case 6:
        tio.c_cflag |= CS6;
        break;
    case 7:
        tio.c_cflag |= CS7;
        break;
    default:
        tio.c_cflag |= CS8;
        break;
    }
    switch (want->parity) {
    case SRX_PARITY_ODD:
        tio.c_cflag |= (tcflag_t)(PARENB | PARODD);
        break;
    case SRX_PARITY_EVEN:
        tio.c_cflag |= PARENB;
        break;
    case SRX_PARITY_MARK:
    case SRX_PARITY_SPACE:
#if defined(CMSPAR)
        tio.c_cflag |= (tcflag_t)(PARENB | CMSPAR);
        if (want->parity == SRX_PARITY_MARK) tio.c_cflag |= PARODD;
        break;
#else
        return refuse(why, why_size, "this system does not do mark or space parity");
#endif
    default:
        break;
    }
    if (want->stop_bits == 2) tio.c_cflag |= CSTOPB;
    if (want->flow == SRX_FLOW_HARDWARE) tio.c_cflag |= CRTSCTS;
    if (want->flow == SRX_FLOW_SOFTWARE) {
        tio.c_iflag |= (tcflag_t)(IXON | IXOFF);
        tio.c_cc[VSTART] = 0x11;
        tio.c_cc[VSTOP] = 0x13;
    }
    tio.c_cc[VMIN] = 1;
    tio.c_cc[VTIME] = 0;

    standard = standard_speed(want->baud, &speed);
#if defined(__APPLE__)
    /* For a speed of its own macOS wants a speed it knows first, and takes
     * the real one by IOSSIOSPEED after every tcsetattr. */
    cfsetispeed(&tio, speed);
    cfsetospeed(&tio, speed);
#else
    /* On Linux a speed of its own leaves the speed bits as they are here
     * (the kernel keeps the speed it has) and is set by termios2 below. */
    if (standard) {
        cfsetispeed(&tio, speed);
        cfsetospeed(&tio, speed);
    }
#endif
    if (tcsetattr(fd, TCSANOW, &tio) != 0) {
        int error = errno;
        put_back(fd, &old, before);
        if (error == EINVAL && srxi_only_speed(want, before))
            return refuse(why, why_size, "the port cannot do %d baud", want->baud);
        system_words(error, words, sizeof words);
        return refuse(why, why_size, "the port refused those settings (%s)", words);
    }
    if (!standard && !set_custom_speed(fd, want->baud)) {
        put_back(fd, &old, before);
        return refuse(why, why_size, "the port cannot do %d baud", want->baud);
    }

    /* tcsetattr succeeds if it could do ANY of what was asked, so read back
     * what the device took. */
    if (tcgetattr(fd, &got) != 0) return 1;
    if ((got.c_cflag & SRX_FORMAT_BITS) != (tio.c_cflag & SRX_FORMAT_BITS)) {
        tcflag_t differs = (got.c_cflag ^ tio.c_cflag) & SRX_FORMAT_BITS;
        put_back(fd, &old, before);
        if (differs & CSIZE) return refuse(why, why_size, "the port does not do %d data bits", want->data_bits);
        if (differs & CSTOPB)
            return refuse(why, why_size, "the port does not do %d stop bit%s", want->stop_bits, want->stop_bits == 1 ? "" : "s");
        if (differs & CRTSCTS) return refuse(why, why_size, "the port does not do hardware flow control");
        return refuse(why, why_size, "the port does not do %s parity", parity_word(want->parity));
    }
    if (standard) {
#if !defined(__APPLE__)
        if (cfgetospeed(&got) != speed) {
            put_back(fd, &old, before);
            return refuse(why, why_size, "the port cannot do %d baud", want->baud);
        }
#endif
    } else {
#if defined(__linux__)
        /* A driver that cannot do a speed says what it did instead: the
         * nearest it can make, or the speed the port had before, or one it
         * falls back on. Two parts in a hundred is what the two ends of a
         * line can differ by. */
        int took = srxi_linux_get_speed(fd);
        double off = took > 0 ? ((double)took - (double)want->baud) / (double)want->baud : 0.0;
        if (off < 0) off = -off;
        if (took > 0 && off > 0.02) {
            put_back(fd, &old, before);
            return refuse(why, why_size, "the port cannot do %d baud (its driver chose %d instead)", want->baud, took);
        }
#endif
    }
    return 1;
}

int srxi_native_configure(srx_native *native, const srx_settings *settings, char *why, size_t why_size)
{
    if (!apply_settings(native->fd, settings, &native->set, why, why_size)) return 0;
    native->set = *settings;
    return 1;
}

/* ------------------------------------------------------------------------- */
/* the lines                                                                  */
/* ------------------------------------------------------------------------- */

/* The lines coming in as SRX_SIGNAL_ bits; -1 if the device has none to
 * read; -2 if the device is gone. */
static int read_signals(int fd)
{
    int bits = 0, mask = 0;
    if (ioctl(fd, TIOCMGET, &bits) != 0) {
        if (errno == ENXIO || errno == ENODEV || errno == EIO || errno == EBADF) return -2;
        return -1;
    }
    if (bits & TIOCM_CTS) mask |= SRX_SIGNAL_CTS;
    if (bits & TIOCM_DSR) mask |= SRX_SIGNAL_DSR;
    if (bits & TIOCM_CAR) mask |= SRX_SIGNAL_DCD;
    if (bits & TIOCM_RNG) mask |= SRX_SIGNAL_RING;
    return mask;
}

int srxi_native_signals(srx_native *native)
{
    int mask = read_signals(native->fd);
    native->looks++;
    return mask < 0 ? -1 : mask;
}

int srxi_native_set_signal(srx_native *native, int signal, int on, char *why, size_t why_size)
{
    int bit = signal == SRX_SIGNAL_DTR ? TIOCM_DTR : TIOCM_RTS;
    char words[64];
    if (ioctl(native->fd, on ? TIOCMBIS : TIOCMBIC, &bit) != 0) {
        system_words(errno, words, sizeof words);
        return refuse(why, why_size, "the port would not set %s (%s)", signal == SRX_SIGNAL_DTR ? "DTR" : "RTS", words);
    }
    return 1;
}

/* A driver that has no breaks refuses to end one as it refuses to begin one,
 * and ending one when none is on is over at once. */
int srxi_native_has_breaks(srx_native *native, char *why, size_t why_size)
{
    char words[64];
    if (ioctl(native->fd, TIOCCBRK) == 0) return 1;
    system_words(errno, words, sizeof words);
    return refuse(why, why_size, "the port would not send a break (%s)", words);
}

void srxi_native_discard(srx_native *native, int input, int output)
{
    if (input && output) tcflush(native->fd, TCIOFLUSH);
    else if (input) tcflush(native->fd, TCIFLUSH);
    else if (output) tcflush(native->fd, TCOFLUSH);
}

size_t srxi_native_out_waiting(srx_native *native)
{
    int waiting = 0;
    if (ioctl(native->fd, TIOCOUTQ, &waiting) != 0 || waiting < 0) return 0;
    return (size_t)waiting;
}

void srxi_native_wake(srx_native *native)
{
    unsigned char byte = 1;
    ssize_t put;
    /* a full pipe already holds a wake: nothing to do about EAGAIN */
    do {
        put = write(native->wake[1], &byte, 1);
    } while (put < 0 && errno == EINTR);
}

/* ------------------------------------------------------------------------- */
/* the port's thread                                                          */
/* ------------------------------------------------------------------------- */

static int would_block(int error) { return error == EAGAIN || error == EWOULDBLOCK || error == EINTR; }

/* For a wait that is not to be shorter than this. */
static int whole_ms(double us) { return (int)((us + 999.0) / 1000.0); }

static void nap(int milliseconds)
{
    struct timeval tv;
    tv.tv_sec = milliseconds / 1000;
    tv.tv_usec = (milliseconds % 1000) * 1000;
    select(0, NULL, NULL, NULL, &tv);
}

/* Waits for the device to have bytes, to take bytes, or for a wake, at most
 * `timeout_ms`. `broken` is set when the system says the device is gone
 * (only poll can: select says it by a read that fails). */
static void wait_ready(srx_native *n, int want_read, int want_write, int timeout_ms, int *readable, int *writable,
                       int *broken)
{
    unsigned char drain[64];
    int woke = 0;
    *readable = *writable = *broken = 0;
#if defined(__APPLE__)
    {
        fd_set rd, wr;
        struct timeval tv;
        int top = n->fd > n->wake[0] ? n->fd : n->wake[0];
        int r;
        FD_ZERO(&rd);
        FD_ZERO(&wr);
        if (want_read) FD_SET(n->fd, &rd);
        if (want_write) FD_SET(n->fd, &wr);
        FD_SET(n->wake[0], &rd);
        tv.tv_sec = timeout_ms / 1000;
        tv.tv_usec = (timeout_ms % 1000) * 1000;
        r = select(top + 1, &rd, &wr, NULL, &tv);
        if (r > 0) {
            *readable = want_read && FD_ISSET(n->fd, &rd);
            *writable = want_write && FD_ISSET(n->fd, &wr);
            woke = FD_ISSET(n->wake[0], &rd);
        } else if (r < 0 && errno == EBADF) {
            *broken = 1;
        } else if (r < 0 && errno != EINTR) {
            nap(timeout_ms < 5 ? timeout_ms : 5);
        }
    }
#else
    {
        struct pollfd p[2];
        int r;
        p[0].fd = n->fd;
        p[0].events = (short)((want_read ? POLLIN : 0) | (want_write ? POLLOUT : 0));
        p[0].revents = 0;
        p[1].fd = n->wake[0];
        p[1].events = POLLIN;
        p[1].revents = 0;
        r = poll(p, 2, timeout_ms);
        if (r > 0) {
            *readable = want_read && (p[0].revents & POLLIN) != 0;
            *writable = want_write && (p[0].revents & POLLOUT) != 0;
            *broken = (p[0].revents & (POLLERR | POLLHUP | POLLNVAL)) != 0;
            woke = (p[1].revents & POLLIN) != 0;
        } else if (r < 0 && errno != EINTR) {
            nap(timeout_ms < 5 ? timeout_ms : 5);
        }
    }
#endif
    if (woke) {
        while (read(n->wake[0], drain, sizeof drain) > 0) {
        }
    }
}

/* The system's own counts of what went wrong on the way in, since the last
 * time. Linux drivers keep them; macOS has nowhere to ask. A driver counts
 * from the day it was loaded, so opening the port asks once, for where its
 * own count starts: left to the thread's first look, whatever went wrong in
 * the moment before that would count as old. */
static void read_errors(srx_native *n, int *framing, int *parity, int *overrun, int *breaks)
{
    *framing = *parity = *overrun = *breaks = 0;
#if defined(__linux__)
    {
        struct serial_icounter_struct now;
        memset(&now, 0, sizeof now);
        if (ioctl(n->fd, TIOCGICOUNT, &now) != 0) return;
        if (n->counts_known) {
            *framing = now.frame - n->counts.frame;
            *parity = now.parity - n->counts.parity;
            *overrun = (now.overrun - n->counts.overrun) + (now.buf_overrun - n->counts.buf_overrun);
            *breaks = now.brk - n->counts.brk;
            if (*framing < 0) *framing = 0;
            if (*parity < 0) *parity = 0;
            if (*overrun < 0) *overrun = 0;
            if (*breaks < 0) *breaks = 0;
        }
        n->counts = now;
        n->counts_known = 1;
    }
#else
    (void)n;
#endif
}

/* The forty-times-a-second look. 0 if it found the device gone. The lines
 * are asked for without the lock, since a USB adapter may have to be asked
 * over the wire; if the stack's thread asked meanwhile, its answer is the
 * newer one, and this one is not told after it. */
static int tick(srx_native *n)
{
    int signals, framing, parity, overrun, breaks;
    int waiting_in = 0, waiting_out = 0;
    unsigned looks;
    srxi_lock();
    looks = n->looks;
    srxi_unlock();
    signals = read_signals(n->fd);
    if (signals == -2) return 0;
    read_errors(n, &framing, &parity, &overrun, &breaks);
    if (ioctl(n->fd, FIONREAD, &waiting_in) != 0) waiting_in = 0;
    if (ioctl(n->fd, TIOCOUTQ, &waiting_out) != 0) waiting_out = 0;
    srxi_lock();
    if (signals >= 0 && looks == n->looks) srxi_report_signals(n->port, signals);
    srxi_report_errors(n->port, framing, parity, overrun, breaks);
    if (waiting_in > 0 && srxi_rx_space(n->port) == 0) srxi_report_full(n->port);
    if (waiting_out <= 0 && srxi_tx_waiting(n->port) == 0) srxi_report_sent(n->port);
    srxi_unlock();
    return 1;
}

/* Takes what the device has, as much as there is room for: how much, 0 at the
 * end of the device, -1 and errno for anything else. In ONE hold of the lock,
 * from the room to the bytes in their place, which it can be because the
 * device is non-blocking. So the stack's thread never finds bytes on their
 * way between the two: input that it throws away goes from the device and
 * from the shim, and none turns up after it. */
static ssize_t take_in(srx_native *n)
{
    ssize_t got = -1;
    size_t space;
    int error = EAGAIN;
    srxi_lock();
    space = srxi_rx_space(n->port);
    if (space > sizeof n->in) space = sizeof n->in;
    if (space > 0) {
        got = read(n->fd, n->in, space);
        error = errno;
        if (got > 0) srxi_rx_deliver(n->port, n->in, (size_t)got);
    }
    srxi_unlock();
    errno = error;
    return got;
}

/* How many more bytes the system is to have now (lock held). On Linux what
 * goes out in half a second, for Linux does not take back what the driver of
 * a USB adapter has: those for FTDI's chips, the CP210x, the CH340 and the
 * PL2303 have no way to forget it. They would take 4096 bytes and more, and
 * all of that would still go out after a stack had thrown its output away,
 * for four seconds at 9600 baud; and a stack that closes the port would
 * stand still for as long. Half a second is far more than this thread is
 * ever late with the next bytes, so the port does not run dry. But a frame
 * that must have no gap in it is not to hang on that: a whole one of
 * Modbus's goes in one piece at any speed. A board that is a USB device
 * itself takes what it gets as fast as it comes, whatever the speed; it has
 * the next bytes as soon as the system says that it is ready for them. */
static size_t system_space(srx_native *n)
{
#if defined(__linux__)
    size_t most = (size_t)n->set.baud / 20, has; /* ten bits to a byte */
    if (most < SRX_AHEAD) most = SRX_AHEAD;
    has = srxi_native_out_waiting(n);
    return has < most ? most - has : 0;
#else
    (void)n;
    return SRX_OUT_CHUNK;
#endif
}

/* Gives the device what waits to be sent, as much as it is to have and takes:
 * how much, 0 if that is nothing, -1 and errno. In one hold of the lock for
 * the same reason: output that the stack throws away is either the shim's or
 * the system's, which both forget it, and never a copy on its way to be
 * sent. */
static ssize_t give_out(srx_native *n)
{
    ssize_t put = 0;
    size_t count;
    unsigned generation = 0;
    int error;
    srxi_lock();
    count = system_space(n);
    count = srxi_tx_peek(n->port, n->out, count < sizeof n->out ? count : sizeof n->out, &generation);
    if (count > 0) put = write(n->fd, n->out, count);
    error = errno;
    if (put > 0) srxi_tx_done(n->port, (size_t)put, generation, srxi_monotonic_us());
    srxi_unlock();
    errno = error;
    return put;
}

/* Turns a break on or off, when its time has come. NOT in one hold of the
 * lock: before Linux begins a break it waits until all that it has been given
 * is sent, the adapter's chip included if its driver can tell, and flow
 * control can hold that up for as long as the other end likes. Some drivers
 * wait for the end of one, too. The stack goes on meanwhile. */
static void tend_break(srx_native *n)
{
    int what, ok;
    srxi_lock();
    what = srxi_break_now(n->port, srxi_native_out_waiting(n));
    srxi_unlock();
    if (what == 0) return;
    ok = ioctl(n->fd, what > 0 ? TIOCSBRK : TIOCCBRK) == 0;
    n->breaking = what > 0 && ok;
    srxi_lock();
    if (what > 0) srxi_report_break_began(n->port, ok);
    else srxi_report_break_ended(n->port);
    srxi_unlock();
}

/* The port is being closed with something still to send: it goes, for a
 * second at most. A script that writes and then closes means it to go. */
static void goodbye(srx_native *n)
{
    double deadline = srxi_monotonic_us() + SRX_GOODBYE_US;
    for (;;) {
        ssize_t put = give_out(n);
        double wait_us;
        int left;
        if (put > 0) continue;
        if (put < 0 && !would_block(errno)) return;
        tend_break(n);
        srxi_lock();
        left = srxi_out_left(n->port) || srxi_native_out_waiting(n) > 0;
        wait_us = srxi_break_wait(n->port, 2000.0);
        srxi_unlock();
        if (!left || srxi_monotonic_us() >= deadline) return;
        nap(whole_ms(wait_us));
    }
}

static void *port_thread(void *arg)
{
    srx_native *n = (srx_native *)arg;
    double last_tick = 0.0;
    char words[64], lost[160];
    int gone = 0;
    int no_more = 0; /* the system said that it was ready for more, and took or was given none */

    lost[0] = 0;
    for (;;) {
        double wait_us, now;
        int stop, want_read, want_write, readable, writable, broken, got_some = 0;

        /* What to wait for. The stack's thread can change any of it while
         * this one waits, so nothing decided here is acted on after the
         * wait: each step below looks again. */
        srxi_lock();
        stop = n->stop;
        want_read = srxi_rx_space(n->port) > 0;
        want_write = srxi_tx_waiting(n->port) > 0 && !no_more;
        wait_us = srxi_break_wait(n->port, SRX_TICK_US);
        srxi_unlock();
        if (stop) break;

        wait_ready(n, want_read, want_write, whole_ms(wait_us), &readable, &writable, &broken);

        if (readable) {
            ssize_t got = take_in(n);
            if (got > 0) {
                got_some = 1;
            } else if (got == 0) {
                /* VMIN is 1 and the device is non-blocking: no bytes is
                 * EAGAIN, so nothing at all is the end of the device */
                snprintf(lost, sizeof lost, "the device was disconnected");
                gone = 1;
            } else if (!would_block(errno)) {
                system_words(errno, words, sizeof words);
                snprintf(lost, sizeof lost, "the device stopped answering (%s)", words);
                gone = 1;
            }
        }
        no_more = 0;
        if (!gone && writable) {
            ssize_t put = give_out(n);
            if (put < 0 && !would_block(errno)) {
                system_words(errno, words, sizeof words);
                snprintf(lost, sizeof lost, "the device stopped taking bytes (%s)", words);
                gone = 1;
            }
            no_more = put <= 0; /* at the next look again: not at once, and so for ever */
        }
        /* A device that hung up may still hold bytes that arrived before it
         * did: they are read first, and the next turn finds the end. */
        if (!gone && broken && !got_some) {
            snprintf(lost, sizeof lost, "the device was disconnected");
            gone = 1;
        }
        if (!gone) tend_break(n);
        now = srxi_monotonic_us();
        if (!gone && now - last_tick >= SRX_TICK_US) {
            last_tick = now;
            if (!tick(n)) {
                snprintf(lost, sizeof lost, "the device was disconnected");
                gone = 1;
            }
        }
        if (gone) {
            n->gone = 1;
            srxi_lock();
            srxi_report_lost(n->port, lost);
            srxi_unlock();
            break;
        }
    }
    if (!gone) goodbye(n);
    /* a break that the second has cut short, or that a device had on when it
     * failed: some keep it on after they are closed */
    if (n->breaking) ioctl(n->fd, TIOCCBRK);
    srxi_lock();
    n->over = 1;
    srxi_unlock();
    return NULL;
}

/* ------------------------------------------------------------------------- */
/* opening and closing                                                        */
/* ------------------------------------------------------------------------- */

static int make_wake_pipe(int ends[2])
{
#if defined(__linux__)
    return pipe2(ends, O_NONBLOCK | O_CLOEXEC) == 0;
#else
    int i;
    if (pipe(ends) != 0) return 0;
    for (i = 0; i < 2; i++) {
        fcntl(ends[i], F_SETFL, fcntl(ends[i], F_GETFL) | O_NONBLOCK);
        fcntl(ends[i], F_SETFD, fcntl(ends[i], F_GETFD) | FD_CLOEXEC);
    }
    return 1;
#endif
}

#if defined(__linux__)
/* THE REST A BLUETOOTH PORT NEEDS (/dev/rfcomm0). The kernel ends its
 * connection behind close(), in the time the device takes to agree to it,
 * and a port that is opened on it meanwhile ends with it. So a stack that
 * closes the port on one card and opens it on the next would have it, and
 * lose it a moment later. An open that comes within a second of such a close
 * waits for what is left of the second. A port that was lost needs no rest,
 * its connection is over: a stack that keeps trying is not held up. */
static double g_radio_closed_us; /* when this program last closed one; under the lock */

static int is_radio(const char *canonical) { return strncmp(canonical, "/dev/rfcomm", 11) == 0; }

static void rest_radio(void)
{
    double left_us = 0.0;
    srxi_lock();
    if (g_radio_closed_us > 0.0) left_us = g_radio_closed_us + SRX_RADIO_REST_US - srxi_monotonic_us();
    srxi_unlock();
    if (left_us > 0.0) nap((int)(left_us / 1000.0) + 1);
}
#endif

#if defined(__linux__)
/* A PORT THAT HAS JUST COME is root's. The kernel makes its node for root
 * alone, and the system's device manager (udev) gives it to the group of
 * those who may use it (dialout) once it has gone through its rules. A stack
 * that opens a board as soon as it is there comes in between, and would tell
 * somebody who is in that group that they may not. So a refusal over a node
 * that was made or changed less than a second ago is not the last word. */
static int is_new(const char *node)
{
    struct stat it;
    struct timespec now;
    double age;
    if (stat(node, &it) != 0 || clock_gettime(CLOCK_REALTIME, &now) != 0) return 0;
    age = (double)(now.tv_sec - it.st_ctim.tv_sec) * 1e6 + (double)(now.tv_nsec - it.st_ctim.tv_nsec) / 1e3;
    return age >= 0.0 && age < SRX_NEW_NODE_US;
}
#endif

/* open() for a port: the descriptor, or -1 and the reason in errno. */
static int open_node(const char *node)
{
    int fd = open(node, O_RDWR | O_NOCTTY | O_NONBLOCK | O_CLOEXEC);
#if defined(__linux__)
    double until = srxi_monotonic_us() + SRX_NEW_NODE_US;
    while (fd < 0 && (errno == EACCES || errno == EPERM)) {
        int error = errno;
        if (!is_new(node) || srxi_monotonic_us() >= until) {
            errno = error;
            return -1;
        }
        nap(10);
        fd = open(node, O_RDWR | O_NOCTTY | O_NONBLOCK | O_CLOEXEC);
    }
#endif
    return fd;
}

/* Nothing is to hold up what the device still has. What the system has of it
 * goes at once, or goes out if its driver cannot forget it (system_space).
 * Only then: on a pseudo terminal "output" is what the far end has yet to
 * read, and a flush with nothing waiting would take bytes that were sent. That
 * and what the adapter's chip has goes out if no flow control holds it back.
 * Linux waits for both, thirty seconds in close() and for ever before it
 * begins a break. */
static void let_go(srx_native *n)
{
    struct termios tio;
    int waiting = 0;
    if (n->set.flow != SRX_FLOW_NONE && tcgetattr(n->fd, &tio) == 0) {
        tio.c_cflag &= ~(tcflag_t)CRTSCTS;
        tio.c_iflag &= ~(tcflag_t)(IXON | IXOFF);
        tcsetattr(n->fd, TCSANOW, &tio);
    }
    if (ioctl(n->fd, TIOCOUTQ, &waiting) != 0 || waiting > 0) tcflush(n->fd, TCOFLUSH);
}

static void shut(srx_native *n)
{
    if (n->fd >= 0) {
        let_go(n);
#if defined(TIOCNXCL)
        ioctl(n->fd, TIOCNXCL);
#endif
        flock(n->fd, LOCK_UN);
        close(n->fd);
    }
    if (n->wake[0] >= 0) close(n->wake[0]);
    if (n->wake[1] >= 0) close(n->wake[1]);
    free(n);
}

srx_native *srxi_native_open(const char *canonical, const srx_settings *settings, srx_port *port, char *why,
                            size_t why_size)
{
    srx_native *n = (srx_native *)calloc(1, sizeof *n);
    sigset_t all, before;
    char words[64];
    int lines = TIOCM_DTR | TIOCM_RTS, error, ignored;

    if (n == NULL) {
        refuse(why, why_size, "out of memory");
        return NULL;
    }
    n->fd = n->wake[0] = n->wake[1] = -1;
    n->port = port;
    n->set = *settings;
    snprintf(n->name, sizeof n->name, "%s", canonical);

#if defined(__linux__)
    if (is_radio(canonical)) rest_radio();
#endif
    n->fd = open_node(canonical);
    if (n->fd < 0) {
        error = errno;
        if (error == ENOENT || error == ENXIO || error == ENODEV || error == ENOTDIR) {
            refuse(why, why_size, "there is no serial port named %s", canonical);
        } else if (error == EACCES || error == EPERM) {
#if defined(__linux__)
            refuse(why, why_size,
                   "this user may not open %s (on Linux, join the group that owns it, often dialout or uucp, and "
                   "log in again)",
                   canonical);
#else
            refuse(why, why_size, "this user may not open %s", canonical);
#endif
        } else if (error == EBUSY) {
            refuse(why, why_size, "%s is in use by another program", canonical);
        } else {
            system_words(error, words, sizeof words);
            refuse(why, why_size, "%s could not be opened (%s)", canonical, words);
        }
        shut(n);
        return NULL;
    }
    if (!isatty(n->fd)) {
        refuse(why, why_size, "%s is not a serial port", canonical);
        /* it was never ours to flush or unlock */
        close(n->fd);
        n->fd = -1;
        shut(n);
        return NULL;
    }
    if (flock(n->fd, LOCK_EX | LOCK_NB) != 0 && (errno == EWOULDBLOCK || errno == EAGAIN)) {
        refuse(why, why_size, "%s is in use by another program", canonical);
        close(n->fd);
        n->fd = -1;
        shut(n);
        return NULL;
    }
#if defined(TIOCEXCL)
    ioctl(n->fd, TIOCEXCL);
#endif
#if defined(__APPLE__)
    if (n->fd >= FD_SETSIZE) {
        refuse(why, why_size, "too many files are open in this program to wait on a serial port");
        shut(n);
        return NULL;
    }
#endif
    if (!apply_settings(n->fd, settings, NULL, why, why_size)) {
        shut(n);
        return NULL;
    }
    /* what was waiting from before this program had the port is not its, and
     * what went wrong before it had its settings is not either */
    read_errors(n, &ignored, &ignored, &ignored, &ignored);
    tcflush(n->fd, TCIOFLUSH);
    /* DTR and RTS on. A port with no such lines (a pseudo terminal) says
     * no, and that is no matter. */
    ioctl(n->fd, TIOCMBIS, &lines);

    if (!make_wake_pipe(n->wake)) {
        refuse(why, why_size, "the system gave no pipe to wake the port's thread with");
        shut(n);
        return NULL;
    }
#if defined(__APPLE__)
    if (n->wake[0] >= FD_SETSIZE) {
        refuse(why, why_size, "too many files are open in this program to wait on a serial port");
        shut(n);
        return NULL;
    }
#endif
    /* The thread takes no signals: whatever the host program handles, it
     * handles on its own threads. */
    sigfillset(&all);
    pthread_sigmask(SIG_BLOCK, &all, &before);
    error = pthread_create(&n->thread, NULL, port_thread, n);
    pthread_sigmask(SIG_SETMASK, &before, NULL);
    if (error != 0) {
        refuse(why, why_size, "the system would not start a thread for the port");
        shut(n);
        return NULL;
    }
    n->started = 1;
    return n;
}

/* Waits until the port's thread is done with the device. It is in a second,
 * unless flow control has it wait for a break to begin (tend_break). */
static void await_thread(srx_native *n)
{
    double until = srxi_monotonic_us() + SRX_GOODBYE_US + SRX_GRACE_US;
    int over = n->set.flow == SRX_FLOW_NONE;
    while (!over) {
        nap(1);
        srxi_lock();
        over = n->over;
        srxi_unlock();
        if (!over && srxi_monotonic_us() >= until) {
            let_go(n);
            over = 1;
        }
    }
}

void srxi_native_close(srx_native *native)
{
#if defined(__linux__)
    int needs_rest;
#endif
    if (native == NULL) return;
    srxi_lock();
    native->stop = 1;
    srxi_unlock();
    srxi_native_wake(native);
    if (native->started) {
        await_thread(native);
        pthread_join(native->thread, NULL);
    }
#if defined(__linux__)
    needs_rest = is_radio(native->name) && !native->gone;
#endif
    shut(native);
#if defined(__linux__)
    if (needs_rest) {
        srxi_lock();
        g_radio_closed_us = srxi_monotonic_us();
        srxi_unlock();
    }
#endif
}

/* ------------------------------------------------------------------------- */
/* the ports the machine has                                                  */
/* ------------------------------------------------------------------------- */

/* Room for the longest text a device has: 126 letters, which is what a USB
 * device can say, of up to three bytes each. A listing has room for less. */
#define SRX_DEVICE_TEXT 512

static srx_listed_port *one_more(srx_listed_port **list, int *count, int *room)
{
    srx_listed_port *entry;
    if (*count == *room) {
        int wider = *room == 0 ? 16 : *room * 2;
        srx_listed_port *grown = (srx_listed_port *)realloc(*list, sizeof(srx_listed_port) * (size_t)wider);
        if (grown == NULL) return NULL;
        *list = grown;
        *room = wider;
    }
    entry = &(*list)[(*count)++];
    memset(entry, 0, sizeof *entry);
    return entry;
}

/* One more port in a stamp: its name, and a number of the system's for it
 * that is another one when a device goes and a second comes under its name. */
static unsigned hash_more(unsigned hash, const char *name, unsigned long long number)
{
    unsigned h = 2166136261u;
    int i;
    for (; *name; name++) h = (h ^ (unsigned char)*name) * 16777619u;
    for (i = 0; i < 8; i++) h = (h ^ (unsigned)((number >> (8 * i)) & 0xFFu)) * 16777619u;
    /* summed, so the order the system lists them in does not matter */
    return hash + h;
}

#if defined(__linux__)

/* Where the kernel says what ttys there are, and where their nodes are.
 * tests/sysfs_test.c compiles this file with two folders of its own here,
 * laid out as the kernel lays them out for devices no test machine has. */
#ifndef SRX_SYSFS_TTY
    #define SRX_SYSFS_TTY "/sys/class/tty"
#endif
#ifndef SRX_DEV_NODES
    #define SRX_DEV_NODES "/dev"
#endif

/* The first line of a small file, without its newline. 0 if unreadable. */
static int file_text(const char *path, char *into, size_t size)
{
    char line[SRX_DEVICE_TEXT];
    FILE *f = fopen(path, "r");
    size_t n;
    into[0] = 0;
    if (f == NULL) return 0;
    if (fgets(line, (int)sizeof line, f) == NULL) line[0] = 0;
    fclose(f);
    n = strlen(line);
    while (n > 0 && (line[n - 1] == '\n' || line[n - 1] == '\r' || line[n - 1] == ' ')) line[--n] = 0;
    srxi_copy_text(into, size, line);
    return 1;
}

static const char *last_part(const char *path)
{
    const char *slash = strrchr(path, '/');
    return slash ? slash + 1 : path;
}

/* The kernel writes hex digits small, in a USB number and in a Bluetooth
 * address; people, and Windows, write them large. */
static void upper_hex(const char *from, char *into, size_t size)
{
    size_t i;
    for (i = 0; i + 1 < size && from[i]; i++) into[i] = (char)((from[i] >= 'a' && from[i] <= 'f') ? from[i] - 32 : from[i]);
    into[i] = 0;
}

/* A Bluetooth serial port, and the serial port of a machine that is itself
 * a USB device (a Raspberry Pi Zero on a PC's USB socket). Both are listed
 * by their names: they have no device behind them in sysfs, a Bluetooth
 * one until it is connected, which opening it does, the other ever. */
static int is_bluetooth_name(const char *tty) { return strncmp(tty, "rfcomm", 6) == 0; }
static int is_gadget_name(const char *tty) { return strncmp(tty, "ttyGS", 5) == 0; }

/* What sysfs knows of one serial port. */
static void describe_linux(const char *tty, srx_listed_port *p)
{
    char path[PATH_MAX], real[PATH_MAX], dir[PATH_MAX], text[256];
    int is_usb = 0;
    char *slash;

    snprintf(path, sizeof path, SRX_SYSFS_TTY "/%.200s/device", tty);
    if (realpath(path, real) == NULL) real[0] = 0;

    /* Bluetooth first: what is above a connected port is the machine's own
     * radio, which is a USB device in most laptops and is not what the port
     * is. Its place is the address of the device at the other end. */
    if (is_bluetooth_name(tty) || strstr(real, "/bluetooth/") != NULL) {
        snprintf(p->transport, sizeof p->transport, "bluetooth");
        snprintf(p->description, sizeof p->description, "Bluetooth serial port");
        snprintf(path, sizeof path, SRX_SYSFS_TTY "/%.200s/address", tty);
        if (file_text(path, text, sizeof text)) upper_hex(text, p->location, sizeof p->location);
        return;
    }
    if (is_gadget_name(tty)) {
        snprintf(p->transport, sizeof p->transport, "usb");
        snprintf(p->description, sizeof p->description, "USB gadget serial port");
        return;
    }

    /* A USB port's device sits under its USB interface, which sits under
     * the USB device: walk up to the folder that has idVendor. */
    snprintf(dir, sizeof dir, "%s", real);
    while (dir[0] == '/' && strlen(dir) > strlen("/sys/devices")) {
        snprintf(path, sizeof path, "%.*s/bInterfaceNumber", (int)(sizeof path - 32), dir);
        if (p->location[0] == 0 && access(path, F_OK) == 0) snprintf(p->location, sizeof p->location, "%s", last_part(dir));
        snprintf(path, sizeof path, "%.*s/idVendor", (int)(sizeof path - 32), dir);
        if (access(path, R_OK) == 0) {
            is_usb = 1;
            break;
        }
        slash = strrchr(dir, '/');
        if (slash == NULL || slash == dir) break;
        *slash = 0;
    }
    if (is_usb) {
        snprintf(p->transport, sizeof p->transport, "usb");
        snprintf(path, sizeof path, "%.*s/idVendor", (int)(sizeof path - 32), dir);
        if (file_text(path, text, sizeof text)) upper_hex(text, p->vendor_id, sizeof p->vendor_id);
        snprintf(path, sizeof path, "%.*s/idProduct", (int)(sizeof path - 32), dir);
        if (file_text(path, text, sizeof text)) upper_hex(text, p->product_id, sizeof p->product_id);
        snprintf(path, sizeof path, "%.*s/manufacturer", (int)(sizeof path - 32), dir);
        file_text(path, p->manufacturer, sizeof p->manufacturer);
        snprintf(path, sizeof path, "%.*s/product", (int)(sizeof path - 32), dir);
        file_text(path, p->product, sizeof p->product);
        snprintf(path, sizeof path, "%.*s/serial", (int)(sizeof path - 32), dir);
        file_text(path, p->serial_number, sizeof p->serial_number);
        if (p->location[0] == 0) snprintf(p->location, sizeof p->location, "%s", last_part(dir));
        if (p->product[0]) snprintf(p->description, sizeof p->description, "%s", p->product);
        else snprintf(p->description, sizeof p->description, "USB serial device %s:%s", p->vendor_id, p->product_id);
        return;
    }
    snprintf(p->transport, sizeof p->transport, "native");
    snprintf(p->description, sizeof p->description, "Serial port");
    snprintf(p->location, sizeof p->location, "%s", real[0] ? last_part(real) : "");
}

/* Whether a name under /sys/class/tty is a serial port: it has a device
 * behind it (a console and a pseudo terminal have none) or is one of the
 * two kinds that never need one, it has a node in /dev, and it is not one
 * of the 8250 driver's places for a UART that is not there (the kernel
 * makes ttyS0 to ttyS31 whatever the machine has; `type` reads 0 for the
 * ones with nothing behind them). */
static int is_port(const char *tty)
{
    char path[PATH_MAX], text[32];
    if (tty[0] == '.') return 0;
    if (!is_bluetooth_name(tty) && !is_gadget_name(tty)) {
        snprintf(path, sizeof path, SRX_SYSFS_TTY "/%.200s/device", tty);
        if (access(path, F_OK) != 0) return 0;
    }
    snprintf(path, sizeof path, SRX_SYSFS_TTY "/%.200s/type", tty);
    if (file_text(path, text, sizeof text) && strcmp(text, "0") == 0) return 0;
    snprintf(path, sizeof path, SRX_DEV_NODES "/%.200s", tty);
    return access(path, F_OK) == 0;
}

int srxi_native_list(srx_listed_port **list, char *why, size_t why_size)
{
    DIR *d = opendir(SRX_SYSFS_TTY);
    struct dirent *e;
    int count = 0, room = 0;
    *list = NULL;
    /* no sysfs (a container that hides it): no ports to name */
    if (d == NULL) return 0;
    while ((e = readdir(d)) != NULL) {
        srx_listed_port *p;
        if (!is_port(e->d_name)) continue;
        p = one_more(list, &count, &room);
        if (p == NULL) {
            closedir(d);
            free(*list);
            *list = NULL;
            refuse(why, why_size, "out of memory");
            return -1;
        }
        snprintf(p->name, sizeof p->name, "/dev/%.200s", e->d_name);
        describe_linux(e->d_name, p);
    }
    closedir(d);
    return count;
}

/* The names that have a node in /dev. The kernel names a tty in sysfs first
 * and makes its node after that, on a busy machine some time after, and it is
 * a port once it has both (is_port). Were the name enough for the stamp, a
 * listing made in between would leave the port out and be taken for right. */
unsigned srxi_native_list_stamp(void)
{
    DIR *d = opendir(SRX_SYSFS_TTY);
    int nodes = open(SRX_DEV_NODES, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    struct dirent *e;
    unsigned hash = 1;
    while (d != NULL && nodes >= 0 && (e = readdir(d)) != NULL) {
        if (e->d_name[0] != '.' && faccessat(nodes, e->d_name, F_OK, 0) == 0) hash = hash_more(hash, e->d_name, e->d_ino);
    }
    if (nodes >= 0) close(nodes);
    if (d != NULL) closedir(d);
    return hash;
}

#else /* macOS */

static void cf_text(CFTypeRef value, char *into, size_t size)
{
    char whole[SRX_DEVICE_TEXT];
    into[0] = 0;
    if (value == NULL || CFGetTypeID(value) != CFStringGetTypeID()) return;
    if (CFStringGetCString((CFStringRef)value, whole, (CFIndex)sizeof whole, kCFStringEncodingUTF8)) srxi_copy_text(into, size, whole);
}

static int cf_number(CFTypeRef value, long long *number)
{
    if (value == NULL || CFGetTypeID(value) != CFNumberGetTypeID()) return 0;
    return CFNumberGetValue((CFNumberRef)value, kCFNumberLongLongType, number) ? 1 : 0;
}

/* A property of ONE entry of the registry (`other` is a second name for it).
 * The registry can be asked for the nearest entry above that has a property
 * as well, and must not be: a board that gives no maker and no serial
 * number of its own, as most clones of an Arduino, would be listed with
 * those of the hub it is plugged into. */
static void entry_text(io_registry_entry_t entry, CFStringRef key, CFStringRef other, char *into, size_t size)
{
    CFTypeRef value = IORegistryEntryCreateCFProperty(entry, key, kCFAllocatorDefault, 0);
    cf_text(value, into, size);
    if (value != NULL) CFRelease(value);
    if (into[0] == 0 && other != NULL) entry_text(entry, other, NULL, into, size);
}

static int entry_number(io_registry_entry_t entry, CFStringRef key, unsigned *number)
{
    CFTypeRef value = IORegistryEntryCreateCFProperty(entry, key, kCFAllocatorDefault, 0);
    long long wide = 0;
    int known = cf_number(value, &wide);
    if (value != NULL) CFRelease(value);
    *number = (unsigned)(wide & 0xFFFFFFFF);
    return known;
}

/* Whether an entry is the work of the Mac's Bluetooth system: by the class
 * of its driver (IOBluetoothSerialClientSerialStreamSync), or, for a driver
 * that runs outside the kernel, by the driver's names for itself. Never by
 * the entry's own name: a USB device's is what the device calls itself, and
 * a board on a cable may have Bluetooth in that. */
static int is_bluetooth(io_registry_entry_t entry)
{
    io_name_t kind;
    char driver[256];
    if (IOObjectGetClass(entry, kind) == KERN_SUCCESS && strstr(kind, "Bluetooth") != NULL) return 1;
    entry_text(entry, CFSTR("IOUserClass"), NULL, driver, sizeof driver);
    if (strstr(driver, "Bluetooth") != NULL) return 1;
    entry_text(entry, CFSTR("CFBundleIdentifier"), NULL, driver, sizeof driver);
    return strstr(driver, "Bluetooth") != NULL;
}

/* What a port belongs to: the nearest thing on the way up from it that is
 * Bluetooth or a USB device. The nearest, because the Mac's own radio is a
 * USB device in many Macs, and is not what a Bluetooth port is. The USB
 * device's entry, for the caller to release, or 0. */
static io_registry_entry_t usb_device_of(io_object_t service, int *bluetooth)
{
    io_registry_entry_t at = service, up = 0;
    *bluetooth = 0;
    IOObjectRetain(at);
    for (;;) {
        if (is_bluetooth(at)) *bluetooth = 1;
        else if (IOObjectConformsTo(at, "IOUSBHostDevice") || IOObjectConformsTo(at, "IOUSBDevice")) return at;
        if (*bluetooth || IORegistryEntryGetParentEntry(at, kIOServicePlane, &up) != KERN_SUCCESS) {
            IOObjectRelease(at);
            return 0;
        }
        IOObjectRelease(at);
        at = up;
    }
}

/* The registry's serial services in `found`, for the caller to go through
 * and to release: 0 when there are none, and then there is nothing to do of
 * either. Returns 0 if the registry could not be asked. */
static int serial_services(io_iterator_t *found)
{
    CFMutableDictionaryRef match = IOServiceMatching(kIOSerialBSDServiceValue);
    *found = 0;
    if (match == NULL) return 0;
    CFDictionarySetValue(match, CFSTR(kIOSerialBSDTypeKey), CFSTR(kIOSerialBSDAllTypes));
    /* MACH_PORT_NULL is "the default port" under every name it has had */
    return IOServiceGetMatchingServices(MACH_PORT_NULL, match, found) == KERN_SUCCESS;
}

int srxi_native_list(srx_listed_port **list, char *why, size_t why_size)
{
    io_iterator_t found = 0;
    io_object_t service;
    int count = 0, room = 0;
    *list = NULL;
    if (!serial_services(&found)) {
        refuse(why, why_size, "the system could not be asked for its serial ports");
        return -1;
    }
    while ((service = IOIteratorNext(found)) != 0) {
        char path[256], tty[128];
        unsigned number;
        int bluetooth = 0;
        io_registry_entry_t usb;
        srx_listed_port *p;

        entry_text(service, CFSTR(kIOCalloutDeviceKey), NULL, path, sizeof path);
        entry_text(service, CFSTR(kIOTTYDeviceKey), NULL, tty, sizeof tty);
        if (path[0] == 0) {
            IOObjectRelease(service);
            continue;
        }
        p = one_more(list, &count, &room);
        if (p == NULL) {
            IOObjectRelease(service);
            IOObjectRelease(found);
            free(*list);
            *list = NULL;
            refuse(why, why_size, "out of memory");
            return -1;
        }
        snprintf(p->name, sizeof p->name, "%s", path);
        /* what macOS calls it, until there is better: HC-05-DevB,
         * debug-console */
        snprintf(p->description, sizeof p->description, "%s", tty);

        usb = usb_device_of(service, &bluetooth);
        /* the two ports of the Bluetooth system itself go by their names too */
        if (bluetooth || strstr(path, "Bluetooth") != NULL || strstr(path, "BLTH") != NULL) {
            snprintf(p->transport, sizeof p->transport, "bluetooth");
        } else if (usb != 0) {
            snprintf(p->transport, sizeof p->transport, "usb");
            if (entry_number(usb, CFSTR("idVendor"), &number)) snprintf(p->vendor_id, sizeof p->vendor_id, "%04X", number & 0xFFFF);
            if (entry_number(usb, CFSTR("idProduct"), &number)) snprintf(p->product_id, sizeof p->product_id, "%04X", number & 0xFFFF);
            if (entry_number(usb, CFSTR("locationID"), &number)) snprintf(p->location, sizeof p->location, "0x%08X", number);
            entry_text(usb, CFSTR("USB Vendor Name"), CFSTR("kUSBVendorString"), p->manufacturer, sizeof p->manufacturer);
            entry_text(usb, CFSTR("USB Product Name"), CFSTR("kUSBProductString"), p->product, sizeof p->product);
            entry_text(usb, CFSTR("USB Serial Number"), CFSTR("kUSBSerialNumberString"), p->serial_number,
                       sizeof p->serial_number);
            if (p->product[0]) snprintf(p->description, sizeof p->description, "%s", p->product);
            else snprintf(p->description, sizeof p->description, "USB serial device %s:%s", p->vendor_id, p->product_id);
        }
        if (usb != 0) IOObjectRelease(usb);
        IOObjectRelease(service);
    }
    IOObjectRelease(found);
    return count;
}

/* The services the listing goes through, by their numbers, which the registry
 * gives once. Not the nodes in /dev, though those are quicker to read: a node
 * is there a moment before its service can be found, and after a device has
 * gone it stays for as long as a program holds the port open. A listing made
 * in between would not be of the ports the stamp stands for. */
unsigned srxi_native_list_stamp(void)
{
    io_iterator_t found = 0;
    io_object_t service;
    unsigned hash = 1;
    if (!serial_services(&found)) return 0;
    while ((service = IOIteratorNext(found)) != 0) {
        uint64_t number = 0;
        if (IORegistryEntryGetRegistryEntryID(service, &number) == KERN_SUCCESS) hash = hash_more(hash, "", number);
        IOObjectRelease(service);
    }
    IOObjectRelease(found);
    return hash;
}

#endif /* Linux or macOS */

#endif /* !_WIN32 */
