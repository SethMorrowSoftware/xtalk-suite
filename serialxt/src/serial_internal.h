/*
 * serial_internal.h
 * ----------------------------------------------------------------------------
 * What the two halves of serialxt's native library say to each other. Not an
 * ABI: nothing here is exported, and nothing outside src/ includes it. Every
 * function here is named srxi_ (i for inside); srx_ is the exported ABI's
 * prefix alone, which is what lets "srx_*" be the whole export list.
 *
 *   serial_shim.c    the flat C ABI (srx_*), the handle table, the buffers a
 *                    stack reads and writes, the event queue, the simulated
 *                    ports. Portable C11.
 *   a BACKEND        the operating system's serial ports: serial_posix.c on
 *                    Linux and macOS, serial_win.c on Windows. It opens the
 *                    device, runs ONE thread per open port that moves bytes
 *                    between the device and the shim's buffers, and lists
 *                    the ports the machine has.
 *
 * THE LOCK. There is one (srxi_lock, srxi_unlock), and it guards everything a
 * port's thread and the stack's thread both touch: the buffers, the event
 * queue, the signals, the counters, the line of breaks. A backend's thread
 * waits for the device WITHOUT the lock. What it decides and what it then
 * does to the device it does in ONE hold of it, wherever the device cannot
 * make it wait: bytes go from the device to the buffer, or from the queue to
 * the device, and the stack's thread never finds it half done. (What a stack
 * throws away in that moment would come back after it.) Where the device can
 * make it wait, it looks again afterwards at what may have changed; turning a
 * break on and off is of that kind, and the shim keeps a word for each half
 * of it. The shim calls a backend with the lock held, except srxi_native_open
 * and srxi_native_close (which start and join the thread) and the two listing
 * calls.
 *
 * NOTHING HERE CALLS SCRIPT (suite rule 1). A backend's thread reports by
 * the srxi_report_* calls below, which append to a queue the stack reads from
 * its own timer.
 * ----------------------------------------------------------------------------
 */
#ifndef SERIALXT_INTERNAL_H
#define SERIALXT_INTERNAL_H

#include <stddef.h>

/* Parity, as srx_settings.parity and as srx_set_format's argument. */
#define SRX_PARITY_NONE 0
#define SRX_PARITY_ODD 1
#define SRX_PARITY_EVEN 2
#define SRX_PARITY_MARK 3
#define SRX_PARITY_SPACE 4

/* Flow control, as srx_settings.flow and as srx_set_flow's argument. */
#define SRX_FLOW_NONE 0
#define SRX_FLOW_HARDWARE 1 /* RTS and CTS */
#define SRX_FLOW_SOFTWARE 2 /* XON and XOFF */

/* The signal lines, as bits. The first four come in from the other end; the
 * last three are what this end puts out. */
#define SRX_SIGNAL_CTS 1
#define SRX_SIGNAL_DSR 2
#define SRX_SIGNAL_DCD 4
#define SRX_SIGNAL_RING 8
#define SRX_SIGNAL_DTR 16
#define SRX_SIGNAL_RTS 32
#define SRX_SIGNAL_BREAK 64
#define SRX_SIGNALS_IN (SRX_SIGNAL_CTS | SRX_SIGNAL_DSR | SRX_SIGNAL_DCD | SRX_SIGNAL_RING)

typedef struct {
    int baud;
    int data_bits; /* 5 to 8 */
    int parity;    /* SRX_PARITY_ */
    int stop_bits; /* 1 or 2 */
    int flow;      /* SRX_FLOW_ */
} srx_settings;

/* One port of the machine, as a listing describes it. Every text is UTF-8
 * and may be empty. */
typedef struct {
    char name[256];        /* what srx_open takes: COM3, /dev/ttyACM0, /dev/cu.usbmodem1101 */
    char description[256]; /* what the system or the device calls it */
    char manufacturer[128];
    char product[128];
    char serial_number[128];
    char vendor_id[8];  /* four hex digits, upper case, USB only */
    char product_id[8]; /* four hex digits, upper case, USB only */
    char transport[16]; /* usb, bluetooth, native, virtual, or empty for unknown */
    char location[128]; /* where it is plugged in, in the system's own words */
} srx_listed_port;

struct srx_port; /* the shim's record of one open port */
typedef struct srx_port srx_port;
struct srx_native; /* a backend's record of one open device */
typedef struct srx_native srx_native;

/* ------------------------------------------------------------------------- */
/* what the shim gives a backend                                              */
/* ------------------------------------------------------------------------- */

void srxi_lock(void);
void srxi_unlock(void);

/* A clock that never goes back, in microseconds. */
double srxi_monotonic_us(void);

/* Whether a refusal of `want` can only be about its speed: nothing else in
 * it is new against `before`, or, for a port that is being opened (`before`
 * is NULL), nothing else is asked for than 8N1 without flow control, which
 * every device does. A refusal then names the speed. */
int srxi_only_speed(const srx_settings *want, const srx_settings *before);

/* A text copied into a buffer of `size` bytes: the whole of it, or as many of
 * its characters as there is room for. It is UTF-8, and a character that was
 * cut in two would not be. */
void srxi_copy_text(char *into, size_t size, const char *text);

/* Every call below is made WITH THE LOCK HELD. */

/* Room left for bytes that arrive. 0 means stop reading the device: what it
 * sends then waits in the system (and flow control, if any, holds it off). */
size_t srxi_rx_space(srx_port *port);

/* Bytes that arrived. Returns how many were taken: all of them, if there is
 * room. A backend asks for the room, takes no more than that from the device
 * and delivers it, all in one hold of the lock (the stack can make the buffer
 * smaller at any other moment), so nothing that came out of the device is
 * dropped. */
size_t srxi_rx_deliver(srx_port *port, const unsigned char *bytes, size_t count);

/* Bytes the stack has written and the device has not taken: how many may go
 * now (those that a break goes before are not among them), a copy of the
 * first of them, and (once the device took some) that they are gone.
 * `generation` changes when the stack throws its output away, so a chunk
 * copied before that is not counted off the queue after it; it went out,
 * though, and counts as sent. `given_at` is when the device was given the
 * chunk (srxi_monotonic_us): it has been busy with it since then. */
size_t srxi_tx_waiting(srx_port *port);
size_t srxi_tx_peek(srx_port *port, unsigned char *into, size_t max, unsigned *generation);
void srxi_tx_done(srx_port *port, size_t count, unsigned generation, double given_at);

/* Whether anything is still to go out: bytes, or a break. */
int srxi_out_left(srx_port *port);

/* BREAKS. The shim knows when one is to begin and to end, and the port's
 * thread does it, WITHOUT the lock: on Linux, turning one on waits until the
 * system has sent all that it holds, and with some chips turning one off
 * waits for its end. Whenever the thread looks at its device it asks
 * srxi_break_now, which has to know how many bytes the system still holds
 * (`held`, as far as it can say). 1 = turn a break on now, -1 = turn it off
 * now, 0 = neither. The thread does that, and reports it before it asks
 * again: srxi_report_break_began (`ok` = 0 if the device refused, and there
 * is no break then) or srxi_report_break_ended. srxi_break_wait is how long
 * it may wait for its device before it asks again, in microseconds: `longest`
 * at most, 0 if there is something to do now. */
int srxi_break_now(srx_port *port, size_t held);
void srxi_report_break_began(srx_port *port, int ok);
void srxi_report_break_ended(srx_port *port);
double srxi_break_wait(srx_port *port, double longest);

/* The lines coming in, as SRX_SIGNAL_ bits: a change since the last report
 * becomes an event. An answer that is older than one the stack's thread got
 * from srxi_native_signals is not reported after it. */
void srxi_report_signals(srx_port *port, int in_signals);

/* Errors the device counted since the last report (0 for none of a kind). */
void srxi_report_errors(srx_port *port, int framing, int parity, int overrun, int breaks);

/* There was no room (srxi_rx_space was 0) while the device had more. */
void srxi_report_full(srx_port *port);

/* Everything written has left the system's own queue. The shim decides
 * whether that is news (it is, once, after a write). */
void srxi_report_sent(srx_port *port);

/* The device is gone (unplugged, or the system gave it up). The thread
 * reports this once and then does nothing more with the device. */
void srxi_report_lost(srx_port *port, const char *why);

/* ------------------------------------------------------------------------- */
/* what a backend gives the shim                                              */
/* ------------------------------------------------------------------------- */

/* A few words for srx_library_version: "Linux", "macOS", "Windows". */
const char *srxi_native_name(void);

/* The name a port is opened and listed under, from what a script typed:
 * "com3" and "COM3:" are COM3; "ttyUSB0" is /dev/ttyUSB0. 0 if the name
 * cannot be one (and `why` says so). No lock needed. */
int srxi_native_canonical(const char *name, char *canonical, size_t size, char *why, size_t why_size);

/* Opens the device, applies the settings and starts the port's thread.
 * NULL if it could not (and `why` says so, as a whole sentence). Called
 * WITHOUT the lock. DTR and RTS are on when it returns. */
srx_native *srxi_native_open(const char *canonical, const srx_settings *settings, srx_port *port, char *why,
                            size_t why_size);

/* Stops the thread and closes the device. Called WITHOUT the lock. The thread
 * first goes on for a second at most, until srxi_out_left says that nothing
 * is left, and no break is on when the device is closed. */
void srxi_native_close(srx_native *native);

/* New settings for an open device. 0 if the device refused them (it keeps
 * the old ones, and `why` says so). */
int srxi_native_configure(srx_native *native, const srx_settings *settings, char *why, size_t why_size);

/* The stack queued output, made room for input, or asked for a break or for
 * the end of one: the thread should look again now. */
void srxi_native_wake(srx_native *native);

/* DTR or RTS (one SRX_SIGNAL_ bit) on or off. */
int srxi_native_set_signal(srx_native *native, int signal, int on, char *why, size_t why_size);

/* Whether the device sends breaks. 0 if it says that it does not (and `why`
 * says so). Asked when none is on and none waits. */
int srxi_native_has_breaks(srx_native *native, char *why, size_t why_size);

/* The lines coming in, read from the device now, or -1 if it cannot say. */
int srxi_native_signals(srx_native *native);

/* Throws away what the SYSTEM holds: input not yet read, output not yet
 * sent. (The shim empties its own buffers itself.) */
void srxi_native_discard(srx_native *native, int input, int output);

/* Bytes that the system has taken off the queue above and not sent yet, as
 * far as it can say. */
size_t srxi_native_out_waiting(srx_native *native);

/* The ports the machine has now, as a block for the caller to free(), and
 * how many; -1 if the system could not be asked (`why` says so). No lock. */
int srxi_native_list(srx_listed_port **list, char *why, size_t why_size);

/* A number that changes when the set of ports does: cheap enough to ask
 * once a second. The set is the one srxi_native_list names: a port that the
 * listing leaves out because the system has not finished it is not in the
 * number yet, so that the number changes when it is. No lock. */
unsigned srxi_native_list_stamp(void);

#endif
