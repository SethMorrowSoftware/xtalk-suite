/*
 * serial_win.c
 * ----------------------------------------------------------------------------
 * The serial ports of Windows (COM1, COM2, ...), as serial_internal.h asks
 * for them: a device opened and set, ONE thread per open device that moves
 * bytes between it and the shim's buffers, and the list of the ports the
 * machine has.
 *
 * OVERLAPPED, and why. A COM port opened the plain way lets ONE call at a
 * time through its handle: while a read waits for a byte, a write, a change
 * of DTR and a look at the lines all wait behind it. Opened with
 * FILE_FLAG_OVERLAPPED every call goes straight to the driver, which is
 * what lets the port's thread wait for the device while the stack's thread
 * sets a line or throws the output away.
 *
 * WHAT THE THREAD DOES. It waits for the first of: an event of the port
 * (WaitCommEvent: a byte arrived, a line changed, an error, a break, the
 * output ran empty), a write it started coming to its end, a wake from the
 * stack's thread, and 25 milliseconds. Then it turns a break on or off if it
 * is time for that, starts the next write, asks the port what happened
 * (ClearCommError: the errors since the last ask and how much waits each way,
 * the write just started included), reads what waits (the read timeouts are
 * set so that a read returns at once with what there is), reads the lines,
 * and reports. The 25 milliseconds are there because some drivers miss an
 * event now and then: nothing waits longer than that for one.
 *
 * ClearCommError tells AND FORGETS the errors, and it is also how a port is
 * asked how much waits in it. So whoever calls it hands on what it was told:
 * the stack's thread, which asks how much is still to be sent, leaves the
 * errors in `errors`, for the port's thread to report with its own.
 * ----------------------------------------------------------------------------
 */
#if defined(_WIN32)

#ifndef _WIN32_WINNT
    #define _WIN32_WINNT 0x0601 /* CancelIoEx, SetupDiGetDevicePropertyW */
#endif
#ifndef WIN32_LEAN_AND_MEAN
    #define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <devpropdef.h>
#include <process.h>
#include <setupapi.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "serial_internal.h"

#define SRX_TICK_US 25000.0
#define SRX_GOODBYE_US 1000000.0
#define SRX_IN_CHUNK 16384
#define SRX_OUT_CHUNK 4096

/* Chunks started in one turn of the thread, so that a fast device does not
 * keep it from its other work. */
#define SRX_WRITES_A_TURN 16

/* Windows ends a wait at a tick of its clock, as much as a sixtieth of a
 * second after its time. A wait for less than this, as after a break, is
 * spent asking instead. */
#define SRX_SHORT_US 2000.0

/* How long a driver may take over a read of what it said it has, and how
 * long over giving back a call that was called off. */
#define SRX_READ_MS 500
#define SRX_CALLED_OFF_MS 2000

/* How long a driver may fail every read, or every write, before that is the
 * end of the port (struct failing). */
#define SRX_FAILING_US 1000000.0

/* The setup classes a COM port's device is in, and the properties that hold
 * the name a USB device gives itself and the instance id of the device it
 * is a part of. Spelled out here, so that this file needs neither
 * <devguid.h> nor <initguid.h> in any order.
 *
 * The parent is asked of the setup database as a property, not of the
 * configuration manager (CM_Get_Parent, CM_Get_Device_ID): those two are in
 * setupapi.dll AND cfgmgr32.dll, and which one a build imports them from is
 * the linker's choice. Asked this way the library imports what it names and
 * no more: kernel32, setupapi and advapi32. */
static const GUID k_class_ports = {0x4D36E978, 0xE325, 0x11CE, {0xBF, 0xC1, 0x08, 0x00, 0x2B, 0xE1, 0x03, 0x18}};
static const GUID k_class_modem = {0x4D36E96D, 0xE325, 0x11CE, {0xBF, 0xC1, 0x08, 0x00, 0x2B, 0xE1, 0x03, 0x18}};
static const GUID k_class_bluetooth = {0xE0CBF06C, 0xCD8B, 0x4647, {0xBB, 0x8A, 0x26, 0x3B, 0x43, 0xF0, 0xF9, 0x74}};
static const DEVPROPKEY k_bus_reported_name = {
    {0x540B947E, 0x8B40, 0x45BC, {0xA8, 0xA2, 0x6A, 0x0B, 0x89, 0x4C, 0xBD, 0xA2}}, 4};
static const DEVPROPKEY k_parent = {{0x4340A6C5, 0x93FA, 0x4706, {0x97, 0x2C, 0x7B, 0x64, 0x80, 0x08, 0xA5, 0xA7}}, 8};

/* A PORT CAN END AND NOT SAY SO. A driver may fail the calls that move
 * bytes and go on answering every look as if nothing were wrong: the port is
 * there, and what was at the other end of it is not. Then the failures are
 * all there is to tell by. One of them can pass, so the call is made again at
 * the next turn; when it has failed for a second, with nothing moved in
 * between, the port is lost, and the last failure is the reason. (Linux and
 * macOS have an error for "not now", and any other there is the end.) */
struct failing {
    double since; /* the first of the failures in a row; 0 = none */
    DWORD error;  /* the last one's reason */
    int over;     /* they are the end of the port */
};

struct srx_native {
    HANDLE h;
    HANDLE thread;
    HANDLE wake;     /* auto-reset: the stack's thread sets it */
    HANDLE ev_read;  /* manual-reset, one for each overlapped call */
    HANDLE ev_write;
    HANDLE ev_event;
    OVERLAPPED ov_read;
    OVERLAPPED ov_write;
    OVERLAPPED ov_event;
    srx_port *port;
    /* the stack's thread only (under the lock) */
    srx_settings set;
    int dtr;
    int rts;
    /* under the lock */
    int stop;
    unsigned looks; /* how often the stack's thread has read the lines itself */
    DWORD errors;   /* what it was told of errors when it asked for something else */
    int writing;    /* a WriteFile is on its way (only the port's thread changes it) */
    /* the port's thread only */
    unsigned char in[SRX_IN_CHUNK];
    unsigned char out[SRX_OUT_CHUNK];
    DWORD event_mask;
    int waiting; /* a WaitCommEvent is on its way */
    unsigned write_generation;
    double write_began_us;
    size_t held;  /* what the driver had to send when it was last asked */
    int breaking; /* it has turned a break on, and not off again */
    struct failing in_fails;
    struct failing out_fails;
    int stuck; /* an overlapped call never came back: nothing of this record is freed */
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

/* The system's reason, in a few words. */
static void system_words(DWORD error, char *into, size_t size)
{
    const char *words = NULL;
    switch (error) {
    case ERROR_FILE_NOT_FOUND:
    case ERROR_PATH_NOT_FOUND:
        words = "there is no such device";
        break;
    case ERROR_ACCESS_DENIED:
        words = "access was denied";
        break;
    case ERROR_SHARING_VIOLATION:
    case ERROR_BUSY:
        words = "the device is busy";
        break;
    case ERROR_IO_DEVICE:
    case ERROR_CRC:
        words = "input/output error";
        break;
    case ERROR_INVALID_PARAMETER:
        words = "the device does not take that";
        break;
    case ERROR_INVALID_FUNCTION:
    case ERROR_NOT_SUPPORTED:
    case ERROR_CALL_NOT_IMPLEMENTED:
        words = "the device does not do that";
        break;
    case ERROR_BAD_COMMAND:
    case ERROR_DEVICE_NOT_CONNECTED:
    case ERROR_GEN_FAILURE:
    case ERROR_NOT_READY:
    case ERROR_DEVICE_REMOVED:
    case ERROR_NO_SUCH_DEVICE:
    case ERROR_DEV_NOT_EXIST:
    case ERROR_INVALID_HANDLE:
        words = "the device is not there";
        break;
    case ERROR_OPERATION_ABORTED:
        words = "the call was called off";
        break;
    case ERROR_NOT_ENOUGH_MEMORY:
    case ERROR_OUTOFMEMORY:
        words = "out of memory";
        break;
    /* a Bluetooth port is a connection, and fails as one (the first of these
     * is what a driver's own time running out becomes: a paired device that
     * is switched off, or out of reach) */
    case ERROR_SEM_TIMEOUT:
    case ERROR_TIMEOUT:
        words = "the device did not answer";
        break;
    case ERROR_NOT_FOUND:
    case ERROR_HOST_DOWN:
    case ERROR_HOST_UNREACHABLE:
    case ERROR_NETWORK_UNREACHABLE:
        words = "the device could not be reached";
        break;
    case ERROR_CONNECTION_REFUSED:
        words = "the device refused the connection";
        break;
    case ERROR_NETNAME_DELETED:
    case ERROR_CONNECTION_ABORTED:
        words = "the device ended the connection";
        break;
    default:
        break;
    }
    if (words != NULL) snprintf(into, size, "%s", words);
    else snprintf(into, size, "system error %lu", (unsigned long)error);
}

const char *srxi_native_name(void) { return "Windows"; }

static int is_name_char(char c)
{
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-' ||
           c == '.';
}

/* COM3, com3, COM3: and \\.\COM3 are one port, COM3. Any other name of a
 * device (a com0com pair is CNCA0 and CNCB0) is taken the same way; what is
 * not a name at all (a path, a drive) is refused here, before anything is
 * opened. */
int srxi_native_canonical(const char *name, char *canonical, size_t size, char *why, size_t why_size)
{
    const char *s = name;
    size_t n, i;
    if (strncmp(s, "\\\\.\\", 4) == 0 || strncmp(s, "//./", 4) == 0) s += 4;
    n = strlen(s);
    if (n > 0 && s[n - 1] == ':') n--;
    if (n == 0) return refuse(why, why_size, "%s is not the name of a serial port (they are COM1, COM2 and so on)", name);
    if (n >= size || n > 200) return refuse(why, why_size, "that port name is too long");
    for (i = 0; i < n; i++) {
        if (!is_name_char(s[i]))
            return refuse(why, why_size, "%s is not the name of a serial port (they are COM1, COM2 and so on)", name);
        canonical[i] = (char)((s[i] >= 'a' && s[i] <= 'z') ? s[i] - 32 : s[i]);
    }
    canonical[n] = 0;
    return 1;
}

/* ------------------------------------------------------------------------- */
/* settings                                                                   */
/* ------------------------------------------------------------------------- */

/* Gives the device its settings. `before` is what it had (NULL when it has
 * just been opened): a device that refuses keeps those. */
static int apply_settings(srx_native *n, const srx_settings *want, const srx_settings *before, char *why, size_t why_size)
{
    char words[64];
    DCB dcb, old;
    memset(&dcb, 0, sizeof dcb);
    dcb.DCBlength = sizeof dcb;
    if (!GetCommState(n->h, &dcb)) {
        system_words(GetLastError(), words, sizeof words);
        return refuse(why, why_size, "the system would not give the port's settings (%s)", words);
    }
    old = dcb;
    dcb.BaudRate = (DWORD)want->baud;
    dcb.ByteSize = (BYTE)want->data_bits;
    switch (want->parity) {
    case SRX_PARITY_ODD:
        dcb.Parity = ODDPARITY;
        break;
    case SRX_PARITY_EVEN:
        dcb.Parity = EVENPARITY;
        break;
    case SRX_PARITY_MARK:
        dcb.Parity = MARKPARITY;
        break;
    case SRX_PARITY_SPACE:
        dcb.Parity = SPACEPARITY;
        break;
    default:
        dcb.Parity = NOPARITY;
        break;
    }
    /* with 5 data bits a UART's "2 stop bits" is one and a half, and that
     * is the only name Windows takes for it */
    if (want->stop_bits == 2) dcb.StopBits = (BYTE)(want->data_bits == 5 ? ONE5STOPBITS : TWOSTOPBITS);
    else dcb.StopBits = ONESTOPBIT;
    dcb.fBinary = TRUE;
    dcb.fParity = want->parity != SRX_PARITY_NONE;
    dcb.fOutxCtsFlow = want->flow == SRX_FLOW_HARDWARE;
    dcb.fOutxDsrFlow = FALSE;
    dcb.fDsrSensitivity = FALSE;
    /* DTR and RTS are part of the settings here: say them as they stand, or
     * a change of speed would move a line (and restart an Arduino) */
    dcb.fDtrControl = n->dtr ? DTR_CONTROL_ENABLE : DTR_CONTROL_DISABLE;
    if (want->flow == SRX_FLOW_HARDWARE) dcb.fRtsControl = RTS_CONTROL_HANDSHAKE;
    else dcb.fRtsControl = n->rts ? RTS_CONTROL_ENABLE : RTS_CONTROL_DISABLE;
    dcb.fOutX = want->flow == SRX_FLOW_SOFTWARE;
    dcb.fInX = want->flow == SRX_FLOW_SOFTWARE;
    dcb.fTXContinueOnXoff = TRUE;
    dcb.XonChar = 0x11;
    dcb.XoffChar = 0x13;
    dcb.XonLim = 2048;
    dcb.XoffLim = 512;
    dcb.fErrorChar = FALSE;
    dcb.fNull = FALSE;
    dcb.fAbortOnError = FALSE;
    if (!SetCommState(n->h, &dcb)) {
        DWORD error = GetLastError();
        /* This one call is several requests to the driver, the speed's
         * first, and nothing says that those before the refused one are
         * taken back. So what the port had is given again, with its lines
         * as they stand. (A port that is only being opened is closed.) */
        if (before != NULL) {
            old.fDtrControl = dcb.fDtrControl;
            if (before->flow != SRX_FLOW_HARDWARE) old.fRtsControl = n->rts ? RTS_CONTROL_ENABLE : RTS_CONTROL_DISABLE;
            SetCommState(n->h, &old);
        }
        if (error == ERROR_INVALID_PARAMETER && srxi_only_speed(want, before))
            return refuse(why, why_size, "the port cannot do %d baud", want->baud);
        system_words(error, words, sizeof words);
        return refuse(why, why_size, "the port refused those settings (%s)", words);
    }
    return 1;
}

int srxi_native_configure(srx_native *native, const srx_settings *settings, char *why, size_t why_size)
{
    if (!apply_settings(native, settings, &native->set, why, why_size)) return 0;
    native->set = *settings;
    return 1;
}

/* What the port is to wake its thread for. A driver that does not know one
 * of them may refuse them all, and then it is asked for the one every
 * driver knows: the rest is seen at the next look, 25 milliseconds later. */
static void choose_events(HANDLE h)
{
    if (!SetCommMask(h, EV_RXCHAR | EV_CTS | EV_DSR | EV_RLSD | EV_RING | EV_ERR | EV_BREAK | EV_TXEMPTY))
        SetCommMask(h, EV_RXCHAR);
}

/* ------------------------------------------------------------------------- */
/* the lines                                                                  */
/* ------------------------------------------------------------------------- */

static int read_signals(HANDLE h)
{
    DWORD status = 0;
    int mask = 0;
    if (!GetCommModemStatus(h, &status)) return -1;
    if (status & MS_CTS_ON) mask |= SRX_SIGNAL_CTS;
    if (status & MS_DSR_ON) mask |= SRX_SIGNAL_DSR;
    if (status & MS_RLSD_ON) mask |= SRX_SIGNAL_DCD;
    if (status & MS_RING_ON) mask |= SRX_SIGNAL_RING;
    return mask;
}

int srxi_native_signals(srx_native *native)
{
    native->looks++;
    return read_signals(native->h);
}

int srxi_native_set_signal(srx_native *native, int signal, int on, char *why, size_t why_size)
{
    char words[64];
    DWORD what;
    if (signal == SRX_SIGNAL_DTR) what = on ? SETDTR : CLRDTR;
    else what = on ? SETRTS : CLRRTS;
    if (!EscapeCommFunction(native->h, what)) {
        system_words(GetLastError(), words, sizeof words);
        return refuse(why, why_size, "the port would not set %s (%s)", signal == SRX_SIGNAL_DTR ? "DTR" : "RTS", words);
    }
    if (signal == SRX_SIGNAL_DTR) native->dtr = on != 0;
    else native->rts = on != 0;
    return 1;
}

/* A driver that has no breaks refuses to end one as it refuses to begin one. */
int srxi_native_has_breaks(srx_native *native, char *why, size_t why_size)
{
    char words[64];
    if (ClearCommBreak(native->h)) return 1;
    system_words(GetLastError(), words, sizeof words);
    return refuse(why, why_size, "the port would not send a break (%s)", words);
}

void srxi_native_discard(srx_native *native, int input, int output)
{
    DWORD what = 0;
    if (input) what |= PURGE_RXCLEAR;
    /* PURGE_TXABORT ends the write the thread has on its way; the shim has
     * already turned its generation, so that write's count is not taken
     * off the new queue */
    if (output) what |= PURGE_TXABORT | PURGE_TXCLEAR;
    if (what) PurgeComm(native->h, what);
}

/* A chunk whose write has not ended is still counted in the shim's own
 * queue, all of it, so what the driver has of it is not counted again. */
size_t srxi_native_out_waiting(srx_native *native)
{
    COMSTAT stat;
    DWORD errors = 0;
    memset(&stat, 0, sizeof stat);
    if (!ClearCommError(native->h, &errors, &stat)) return 0; /* the port's thread finds out too, and says so */
    native->errors |= errors;
    return native->writing ? 0 : (size_t)stat.cbOutQue;
}

void srxi_native_wake(srx_native *native) { SetEvent(native->wake); }

/* ------------------------------------------------------------------------- */
/* the port's thread                                                          */
/* ------------------------------------------------------------------------- */

/* For a wait that is not to be shorter than this. */
static DWORD whole_ms(double us) { return (DWORD)((us + 999.0) / 1000.0); }

static void fails(struct failing *way, DWORD error)
{
    double now = srxi_monotonic_us();
    if (way->since == 0.0) way->since = now;
    way->error = error;
    way->over = now - way->since >= SRX_FAILING_US;
}

/* The write on its way came to an end: counts off what it sent. 0 if the
 * driver failed it. */
static int finish_write(srx_native *n)
{
    DWORD wrote = 0;
    int ended = GetOverlappedResult(n->h, &n->ov_write, &wrote, FALSE) != 0;
    DWORD error = GetLastError();
    unsigned now = 0;
    srxi_lock();
    n->writing = 0;
    if (wrote > 0) srxi_tx_done(n->port, (size_t)wrote, n->write_generation, n->write_began_us);
    srxi_tx_peek(n->port, n->out, 0, &now);
    srxi_unlock();
    /* one that the stack threw away was called off, and is no failure */
    if (wrote > 0 || ended || now != n->write_generation) {
        n->out_fails.since = 0.0;
        return 1;
    }
    fails(&n->out_fails, error);
    return 0;
}

/* A write whose bytes the stack has thrown away is to end, and PURGE_TXABORT
 * has told the driver so. One that keeps it even then is asked for it back,
 * at every look until it gives it: nothing else is sent before it does.
 * (Wine's keeps it until its bytes have gone, and about once in a thousand
 * times for ever.) */
static void call_back_write(srx_native *n)
{
    unsigned now = 0;
    if (!n->writing) return;
    srxi_lock();
    srxi_tx_peek(n->port, n->out, 0, &now);
    srxi_unlock();
    if (now != n->write_generation) CancelIoEx(n->h, &n->ov_write);
}

/* Starts sending what the stack has queued, a chunk at a time, until a
 * chunk does not finish at once (then `writing` is set and its event will
 * say when) or there is no more. Without the lock: a driver should not wait
 * in WriteFile for an overlapped call, and if one does the stack is not to
 * wait with it. */
static void start_writes(srx_native *n)
{
    int turn;
    for (turn = 0; turn < SRX_WRITES_A_TURN && !n->writing; turn++) {
        unsigned generation = 0, now = 0;
        size_t count;
        DWORD wrote = 0, error = 0;
        int ended;
        srxi_lock();
        count = srxi_tx_peek(n->port, n->out, sizeof n->out, &generation);
        n->writing = count > 0;
        srxi_unlock();
        if (count == 0) {
            n->out_fails.since = 0.0;
            return;
        }
        memset(&n->ov_write, 0, sizeof n->ov_write);
        n->ov_write.hEvent = n->ev_write;
        ResetEvent(n->ev_write);
        n->write_generation = generation;
        n->write_began_us = srxi_monotonic_us();
        ended = WriteFile(n->h, n->out, (DWORD)count, &wrote, &n->ov_write) != 0;
        if (!ended) error = GetLastError();
        if (!ended && error != ERROR_IO_PENDING) {
            ended = 1;
            wrote = 0;
            fails(&n->out_fails, error);
        } else if (ended && wrote > 0) {
            n->out_fails.since = 0.0;
        }
        srxi_lock();
        srxi_tx_peek(n->port, n->out, 0, &now);
        if (ended) {
            n->writing = 0;
            if (wrote > 0 && now == generation) srxi_tx_done(n->port, (size_t)wrote, generation, n->write_began_us);
        }
        srxi_unlock();
        /* If the stack threw its output away since the chunk was copied, it
         * may have told the driver so before the driver had it. So the
         * driver is told again: all that it holds is from before that. */
        if (now != generation) PurgeComm(n->h, PURGE_TXABORT | PURGE_TXCLEAR);
        if (ended && wrote == 0) return; /* it took nothing: ask again later */
    }
}

/* The end of a read that did not end at once: 0 if it failed (`got` is what
 * it brought even so). The driver has the bytes, so it takes a moment. The
 * stack waits with it, for the lock is held, and is not to wait for ever: a
 * driver that keeps the read is asked for it back, and one that keeps it
 * even then has it for good (`stuck`). */
static int finish_read(srx_native *n, DWORD *got)
{
    if (WaitForSingleObject(n->ev_read, SRX_READ_MS) != WAIT_OBJECT_0) {
        CancelIoEx(n->h, &n->ov_read);
        if (WaitForSingleObject(n->ev_read, SRX_CALLED_OFF_MS) != WAIT_OBJECT_0) {
            n->stuck = 1;
            return 0;
        }
    }
    return GetOverlappedResult(n->h, &n->ov_read, got, FALSE) != 0;
}

/* What the driver has not sent yet: at least a byte of a write that is still
 * on its way, whatever it says of that. */
static size_t held_by(const srx_native *n, const COMSTAT *stat) { return n->writing ? stat->cbOutQue + 1 : stat->cbOutQue; }

/* One look at the port and everything that follows from it. 0 (with the
 * reason in `lost`) if the device is gone. */
static int service(srx_native *n, char *lost, size_t lost_size)
{
    char words[64];
    COMSTAT stat;
    DWORD errors = 0, waiting_in;
    unsigned looks;
    int signals, full = 0, turns, failed;

    /* out, and only then the look: what a driver took at once it may hold
     * for a while, and it is not sent before the driver says so. After a
     * write that failed the next one waits for the next turn, or a driver
     * that fails them all would keep the thread running in circles. */
    call_back_write(n);
    failed = n->writing && WaitForSingleObject(n->ev_write, 0) == WAIT_OBJECT_0 && !finish_write(n);
    if (!failed) start_writes(n);

    memset(&stat, 0, sizeof stat);
    if (!ClearCommError(n->h, &errors, &stat)) {
        system_words(GetLastError(), words, sizeof words);
        snprintf(lost, lost_size, "the device was disconnected (%s)", words);
        return 0;
    }
    if (n->out_fails.over) {
        system_words(n->out_fails.error, words, sizeof words);
        snprintf(lost, lost_size, "the device stopped taking bytes (%s)", words);
        return 0;
    }
    waiting_in = stat.cbInQue;
    n->held = held_by(n, &stat);

    /* in: with these timeouts a read returns at once with what there is. In
     * ONE hold of the lock, from the room to the bytes in their place, so
     * that the stack's thread never finds bytes on their way between the
     * two: input that it throws away goes from the driver and from the shim,
     * and none turns up after it. */
    failed = 0;
    for (turns = 0; turns < 64 && waiting_in > 0; turns++) {
        DWORD got = 0, want, error = 0;
        size_t space;
        int ok = 0;
        srxi_lock();
        space = srxi_rx_space(n->port);
        if (space > 0) {
            want = waiting_in < sizeof n->in ? waiting_in : (DWORD)sizeof n->in;
            if (want > space) want = (DWORD)space;
            memset(&n->ov_read, 0, sizeof n->ov_read);
            n->ov_read.hEvent = n->ev_read;
            ResetEvent(n->ev_read);
            ok = ReadFile(n->h, n->in, want, &got, &n->ov_read) != 0;
            if (!ok && GetLastError() == ERROR_IO_PENDING) ok = finish_read(n, &got);
            if (!ok) error = GetLastError();
            if (got > 0) srxi_rx_deliver(n->port, n->in, (size_t)got);
        } else {
            full = 1;
        }
        srxi_unlock();
        if (n->stuck) {
            snprintf(lost, lost_size, "the device stopped answering");
            return 0;
        }
        if (!ok && got == 0 && error != 0) {
            fails(&n->in_fails, error == ERROR_OPERATION_ABORTED ? ERROR_TIMEOUT : error);
            failed = 1;
        }
        if (!ok || got == 0) break;
        waiting_in -= got < waiting_in ? got : waiting_in;
    }
    if (!failed) n->in_fails.since = 0.0;
    if (n->in_fails.over) {
        system_words(n->in_fails.error, words, sizeof words);
        snprintf(lost, lost_size, "the device stopped answering (%s)", words);
        return 0;
    }

    srxi_lock();
    looks = n->looks;
    srxi_unlock();
    signals = read_signals(n->h);
    srxi_lock();
    errors |= n->errors;
    n->errors = 0;
    srxi_report_errors(n->port, (errors & CE_FRAME) ? 1 : 0, (errors & CE_RXPARITY) ? 1 : 0,
                       ((errors & CE_OVERRUN) ? 1 : 0) + ((errors & CE_RXOVER) ? 1 : 0), (errors & CE_BREAK) ? 1 : 0);
    if (full && srxi_rx_space(n->port) == 0) srxi_report_full(n->port);
    /* if the stack's thread read the lines meanwhile, its answer is the newer
     * one, and this one is not told after it */
    if (signals >= 0 && looks == n->looks) srxi_report_signals(n->port, signals);
    if (n->held == 0 && srxi_tx_waiting(n->port) == 0) srxi_report_sent(n->port);
    srxi_unlock();
    return 1;
}

/* Ends the overlapped calls that are still on their way. Their records are
 * in the native block, which must outlive them: 0 if one never came back. */
static int call_off(srx_native *n)
{
    int clean = 1;
    /* a new mask ends a WaitCommEvent at once; CancelIoEx ends the rest */
    SetCommMask(n->h, 0);
    CancelIoEx(n->h, NULL);
    if (n->writing) {
        if (WaitForSingleObject(n->ev_write, SRX_CALLED_OFF_MS) == WAIT_OBJECT_0) finish_write(n);
        else clean = 0;
    }
    if (n->waiting) {
        if (WaitForSingleObject(n->ev_event, SRX_CALLED_OFF_MS) == WAIT_OBJECT_0) n->waiting = 0;
        else clean = 0;
    }
    return clean;
}

/* Turns a break on or off, when its time has come. NOT in one hold of the
 * lock: a driver may have to ask its device for it, and wait, and the stack
 * is not to wait with it. */
static void tend_break(srx_native *n)
{
    int what, ok;
    srxi_lock();
    what = srxi_break_now(n->port, n->held);
    srxi_unlock();
    if (what == 0) return;
    ok = (what > 0 ? SetCommBreak(n->h) : ClearCommBreak(n->h)) != 0;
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
        COMSTAT stat;
        DWORD errors = 0;
        double wait_us;
        int left, failed;
        call_back_write(n);
        failed = n->writing && WaitForSingleObject(n->ev_write, 2) == WAIT_OBJECT_0 && !finish_write(n);
        if (!n->writing && !failed) start_writes(n);
        memset(&stat, 0, sizeof stat);
        if (!ClearCommError(n->h, &errors, &stat)) return;
        n->held = held_by(n, &stat);
        tend_break(n);
        srxi_lock();
        left = srxi_out_left(n->port);
        wait_us = srxi_break_wait(n->port, 2000.0);
        srxi_unlock();
        if (!left && n->held == 0) return;
        if (srxi_monotonic_us() >= deadline) return;
        if (!n->writing) Sleep(whole_ms(wait_us));
    }
}

static unsigned __stdcall port_thread(void *arg)
{
    srx_native *n = (srx_native *)arg;
    char lost[160];
    int gone = 0;

    lost[0] = 0;
    for (;;) {
        HANDLE handles[3];
        DWORD count = 0, result;
        double wait_us, began;
        int stop, woke_for_event = 0;

        srxi_lock();
        stop = n->stop;
        wait_us = srxi_break_wait(n->port, SRX_TICK_US);
        srxi_unlock();
        if (stop) break;

        if (!n->waiting) {
            memset(&n->ov_event, 0, sizeof n->ov_event);
            n->ov_event.hEvent = n->ev_event;
            ResetEvent(n->ev_event);
            n->event_mask = 0;
            /* An answer at once with something in it: look now. An answer
             * at once with nothing (no driver should) waits out the tick
             * like any other turn, so that it cannot spin. Any error: the
             * look below says whether the port is gone. */
            if (WaitCommEvent(n->h, &n->event_mask, &n->ov_event)) woke_for_event = n->event_mask != 0;
            else if (GetLastError() == ERROR_IO_PENDING) n->waiting = 1;
        }
        if (!woke_for_event) {
            handles[count++] = n->wake;
            if (n->waiting) handles[count++] = n->ev_event;
            if (n->writing) handles[count++] = n->ev_write;
            began = srxi_monotonic_us();
            do {
                result = WaitForMultipleObjects(count, handles, FALSE, wait_us < SRX_SHORT_US ? 0 : whole_ms(wait_us));
                if (result == WAIT_FAILED) Sleep(5);
                if (result != WAIT_TIMEOUT || wait_us >= SRX_SHORT_US) break;
                Sleep(0);
            } while (srxi_monotonic_us() - began < wait_us);
        }
        if (n->waiting && WaitForSingleObject(n->ev_event, 0) == WAIT_OBJECT_0) {
            DWORD ignored = 0;
            GetOverlappedResult(n->h, &n->ov_event, &ignored, FALSE);
            n->waiting = 0;
        }

        tend_break(n);
        /* A wake, an event and a finished write all ask for a look now; with
         * none of them, one look a tick. */
        if (!service(n, lost, sizeof lost)) {
            gone = 1;
            break;
        }
    }
    if (!gone) goodbye(n);
    /* a break that the second has cut short, or that a device had on when it
     * failed: some keep it on after they are closed */
    if (n->breaking) ClearCommBreak(n->h);
    if (!call_off(n)) n->stuck = 1;
    if (gone) {
        srxi_lock();
        srxi_report_lost(n->port, lost);
        srxi_unlock();
    }
    return 0;
}

/* ------------------------------------------------------------------------- */
/* opening and closing                                                        */
/* ------------------------------------------------------------------------- */

static void shut(srx_native *n)
{
    if (n->h != INVALID_HANDLE_VALUE) {
        /* What the system still holds of the output would make the close
         * wait for it, so it goes; with nothing waiting, nothing is purged. */
        COMSTAT stat;
        DWORD errors = 0;
        memset(&stat, 0, sizeof stat);
        if (!ClearCommError(n->h, &errors, &stat) || stat.cbOutQue > 0) PurgeComm(n->h, PURGE_TXABORT | PURGE_TXCLEAR);
        CloseHandle(n->h);
    }
    if (n->stuck) return; /* an overlapped call may still write to this block */
    if (n->wake != NULL) CloseHandle(n->wake);
    if (n->ev_read != NULL) CloseHandle(n->ev_read);
    if (n->ev_write != NULL) CloseHandle(n->ev_write);
    if (n->ev_event != NULL) CloseHandle(n->ev_event);
    free(n);
}

srx_native *srxi_native_open(const char *canonical, const srx_settings *settings, srx_port *port, char *why,
                             size_t why_size)
{
    srx_native *n = (srx_native *)calloc(1, sizeof *n);
    COMMTIMEOUTS timeouts;
    wchar_t path[300];
    char words[64];
    DCB probe;
    DWORD error, ignored;
    size_t i;
    uintptr_t thread;

    if (n == NULL) {
        refuse(why, why_size, "out of memory");
        return NULL;
    }
    n->h = INVALID_HANDLE_VALUE;
    n->port = port;
    n->set = *settings;
    n->dtr = 1;
    n->rts = 1;

    /* \\.\COM10 is the only spelling that opens every COM port (a name is
     * 200 letters at most, all of them ASCII: srxi_native_canonical) */
    wcscpy(path, L"\\\\.\\");
    for (i = 0; canonical[i] && i < 200; i++) path[4 + i] = (wchar_t)(unsigned char)canonical[i];
    path[4 + i] = 0;

    n->h = CreateFileW(path, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, NULL);
    if (n->h == INVALID_HANDLE_VALUE) {
        error = GetLastError();
        if (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND || error == ERROR_INVALID_NAME ||
            error == ERROR_BAD_PATHNAME) {
            refuse(why, why_size, "there is no serial port named %s", canonical);
        } else if (error == ERROR_ACCESS_DENIED || error == ERROR_SHARING_VIOLATION || error == ERROR_BUSY) {
            refuse(why, why_size, "%s is in use by another program (or this user may not open it)", canonical);
        } else {
            system_words(error, words, sizeof words);
            refuse(why, why_size, "%s could not be opened (%s)", canonical, words);
        }
        shut(n);
        return NULL;
    }
    memset(&probe, 0, sizeof probe);
    probe.DCBlength = sizeof probe;
    if (!GetCommState(n->h, &probe)) {
        refuse(why, why_size, "%s is not a serial port", canonical);
        /* it was never ours to purge */
        CloseHandle(n->h);
        n->h = INVALID_HANDLE_VALUE;
        shut(n);
        return NULL;
    }
    /* room in the driver for what arrives between two turns of the thread */
    SetupComm(n->h, 65536, 65536);
    if (!apply_settings(n, settings, NULL, why, why_size)) {
        shut(n);
        return NULL;
    }
    /* A read returns at once with what has arrived (even nothing); a write
     * never gives up by itself. */
    memset(&timeouts, 0, sizeof timeouts);
    timeouts.ReadIntervalTimeout = MAXDWORD;
    SetCommTimeouts(n->h, &timeouts);
    /* what was waiting from before this program had the port is not its, and
     * what went wrong before it had its settings is not either (the port's
     * thread, which asks this from here on, has not started) */
    PurgeComm(n->h, PURGE_RXCLEAR | PURGE_TXCLEAR | PURGE_RXABORT | PURGE_TXABORT);
    ClearCommError(n->h, &ignored, NULL);
    choose_events(n->h);

    n->wake = CreateEventW(NULL, FALSE, FALSE, NULL);
    n->ev_read = CreateEventW(NULL, TRUE, FALSE, NULL);
    n->ev_write = CreateEventW(NULL, TRUE, FALSE, NULL);
    n->ev_event = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (n->wake == NULL || n->ev_read == NULL || n->ev_write == NULL || n->ev_event == NULL) {
        refuse(why, why_size, "the system gave no events to run the port with");
        shut(n);
        return NULL;
    }
    thread = _beginthreadex(NULL, 0, port_thread, n, 0, NULL);
    if (thread == 0) {
        refuse(why, why_size, "the system would not start a thread for the port");
        shut(n);
        return NULL;
    }
    n->thread = (HANDLE)thread;
    return n;
}

void srxi_native_close(srx_native *native)
{
    if (native == NULL) return;
    srxi_lock();
    native->stop = 1;
    srxi_unlock();
    srxi_native_wake(native);
    if (native->thread != NULL) {
        WaitForSingleObject(native->thread, INFINITE);
        CloseHandle(native->thread);
    }
    shut(native);
}

/* ------------------------------------------------------------------------- */
/* the ports the machine has                                                  */
/* ------------------------------------------------------------------------- */

/* Room for the longest text that Windows is asked for here, its end
 * included; the longest is an instance id. */
#define SRX_WIDE_TEXT 512

/* Such a text as UTF-8 (three bytes at most for each of its units), or as
 * much of it as there is room for. */
static void utf8_from_wide(const wchar_t *wide, char *into, size_t size)
{
    char whole[SRX_WIDE_TEXT * 3];
    into[0] = 0;
    if (WideCharToMultiByte(CP_UTF8, 0, wide, -1, whole, (int)sizeof whole, NULL, NULL) > 0) srxi_copy_text(into, size, whole);
}

static char upper_of(char c) { return (c >= 'a' && c <= 'z') ? (char)(c - 32) : c; }

static void make_upper(char *text)
{
    for (; *text; text++) *text = upper_of(*text);
}

static int has_nocase(const char *text, const char *part)
{
    size_t n = strlen(part);
    for (; *text; text++) {
        size_t i = 0;
        while (i < n && text[i] && upper_of(text[i]) == upper_of(part[i])) i++;
        if (i == n) return 1;
    }
    return 0;
}

/* Four hex digits after `key` in `text` ("VID_2341" or "VID&00012341"
 * gives the last four), upper case; empty if there are none. */
static void hex4_after(const char *text, const char *key, char *into, size_t size)
{
    const char *at;
    size_t n = strlen(key), i, digits;
    into[0] = 0;
    if (size < 5) return;
    for (at = text; *at; at++) {
        for (i = 0; i < n && at[i] && upper_of(at[i]) == key[i]; i++) {
        }
        if (i < n) continue;
        at += n;
        if (*at == '_' || *at == '&') at++;
        for (digits = 0; (at[digits] >= '0' && at[digits] <= '9') || (upper_of(at[digits]) >= 'A' && upper_of(at[digits]) <= 'F');
             digits++) {
        }
        if (digits < 4) return;
        at += digits - 4;
        for (i = 0; i < 4; i++) into[i] = upper_of(at[i]);
        into[4] = 0;
        return;
    }
}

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

/* The serial number of a USB device from its instance id: the part after
 * the last backslash, when Windows did not make that part up itself (a
 * made-up one has an ampersand in it). An FTDI chip's is the third part of
 * VID_0403+PID_6001+A50285BIA, less the letter of its port, and made up in
 * the same way for a chip that has none (VID_0403+PID_6001+5&2E1B8CF2&0&1). */
static void serial_from_instance(const char *instance, char *into, size_t size)
{
    const char *last = strrchr(instance, '\\');
    into[0] = 0;
    if (has_nocase(instance, "FTDIBUS\\")) {
        const char *plus = strchr(instance, '+');
        if (plus != NULL) plus = strchr(plus + 1, '+');
        if (plus != NULL) {
            size_t n = 0;
            plus++;
            while (plus[n] && plus[n] != '\\' && plus[n] != '&' && n + 1 < size) n++;
            if (n > 1 && plus[n] != '&') {
                memcpy(into, plus, n - 1);
                into[n - 1] = 0;
            }
        }
        return;
    }
    if (last == NULL || strchr(last, '&') != NULL) return;
    snprintf(into, size, "%s", last + 1);
}

/* The device at the other end of a Bluetooth port, from the port's
 * instance id: the twelve hex digits between its last ampersand and its
 * last underline, as in
 *   BTHENUM\{00001101-...}_LOCALMFG&0000\7&2A4F5D3C&0&98D331F51A2B_C00000000
 * 1 and the address, written 98:D3:31:F5:1A:2B; 0 if the twelve are zeros,
 * which is the port Windows keeps for devices that connect to this PC; -1
 * if the id has no such part. */
static int address_from_instance(const char *instance, char *into, size_t size)
{
    const char *at = strrchr(instance, '&');
    size_t i, o = 0;
    int zeros = 1;
    into[0] = 0;
    if (at == NULL || size < 18) return -1;
    at++;
    for (i = 0; i < 12; i++) {
        char c = upper_of(at[i]);
        if (!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'F'))) {
            into[0] = 0;
            return -1;
        }
        if (c != '0') zeros = 0;
        if (i > 0 && i % 2 == 0) into[o++] = ':';
        into[o++] = c;
        into[o] = 0;
    }
    if (zeros || at[12] != '_') into[0] = 0;
    if (at[12] != '_') return -1;
    return zeros ? 0 : 1;
}

/* A text property of a device, as UTF-8; empty if it has none. The setup
 * database keeps a driver's words as the place where they stand, with the
 * words behind it ("@oem5.inf,%ftdi%;FTDI"). Windows gives the words;
 * programs have been given the whole, so what is before them is left out. */
static void device_text(HDEVINFO set, SP_DEVINFO_DATA *device, DWORD property, char *into, size_t size)
{
    wchar_t wide[SRX_WIDE_TEXT];
    const wchar_t *words;
    DWORD type = 0;
    into[0] = 0;
    memset(wide, 0, sizeof wide);
    if (!SetupDiGetDeviceRegistryPropertyW(set, device, property, &type, (PBYTE)wide, sizeof wide - sizeof(wchar_t), NULL))
        return;
    if (type != REG_SZ && type != REG_MULTI_SZ) return;
    words = wcsstr(wide, L"%;");
    utf8_from_wide(words != NULL ? words + 2 : wide, into, size); /* of a list, the first */
}

/* A device's instance id, as UTF-8; empty if the system will not say. */
static void instance_text(HDEVINFO set, SP_DEVINFO_DATA *device, char *into, size_t size)
{
    wchar_t wide[SRX_WIDE_TEXT];
    into[0] = 0;
    memset(wide, 0, sizeof wide);
    if (SetupDiGetDeviceInstanceIdW(set, device, wide, (DWORD)(sizeof wide / sizeof wide[0]) - 1, NULL))
        utf8_from_wide(wide, into, size);
}

/* One of the newer properties of a device, those that have a key of their
 * own: a text, as UTF-8; empty if it has none. */
static void device_property(HDEVINFO set, SP_DEVINFO_DATA *device, const DEVPROPKEY *key, char *into, size_t size)
{
    wchar_t wide[SRX_WIDE_TEXT];
    DEVPROPTYPE kind = 0;
    into[0] = 0;
    memset(wide, 0, sizeof wide);
    if (SetupDiGetDevicePropertyW(set, device, key, &kind, (PBYTE)wide, sizeof wide - sizeof(wchar_t), NULL, 0) &&
        kind == DEVPROP_TYPE_STRING)
        utf8_from_wide(wide, into, size);
}

/* The same of a device that is known by its instance id. */
static void property_of(const char *instance, const DEVPROPKEY *key, char *into, size_t size)
{
    wchar_t wide[SRX_WIDE_TEXT];
    SP_DEVINFO_DATA device;
    HDEVINFO set;
    into[0] = 0;
    if (MultiByteToWideChar(CP_UTF8, 0, instance, -1, wide, SRX_WIDE_TEXT) == 0) return;
    set = SetupDiCreateDeviceInfoList(NULL, NULL);
    if (set == INVALID_HANDLE_VALUE) return;
    memset(&device, 0, sizeof device);
    device.cbSize = sizeof device;
    if (SetupDiOpenDeviceInfoW(set, wide, NULL, 0, &device)) device_property(set, &device, key, into, size);
    SetupDiDestroyDeviceInfoList(set);
}

/* Whether a device is a part of a USB device, and not one itself: a function
 * of a board that has several (USB\VID_2341&PID_8036&MI_00\...), or a port
 * of an FTDI chip, for which FTDI's driver makes devices of its own. */
static int is_part(const char *instance) { return has_nocase(instance, "&MI_") || has_nocase(instance, "FTDIBUS\\"); }

/* The name of a paired Bluetooth device ("HC-05"), by its address: the
 * device has an entry of its own in the setup database, beside those of
 * its ports, whose instance id begins BTHENUM\DEV_98D331F51A2B. */
static void bluetooth_name(const char *address, char *into, size_t size)
{
    HDEVINFO set = SetupDiGetClassDevsW(&k_class_bluetooth, NULL, NULL, 0);
    SP_DEVINFO_DATA device;
    char want[32] = "\\DEV_", instance[512];
    size_t n = strlen(want);
    DWORD index;
    into[0] = 0;
    if (set == INVALID_HANDLE_VALUE) return;
    for (; *address && n + 1 < sizeof want; address++) {
        if (*address != ':') want[n++] = *address;
    }
    want[n] = 0;
    for (index = 0; into[0] == 0; index++) {
        memset(&device, 0, sizeof device);
        device.cbSize = sizeof device;
        if (!SetupDiEnumDeviceInfo(set, index, &device)) break;
        instance_text(set, &device, instance, sizeof instance);
        if (has_nocase(instance, want)) device_text(set, &device, SPDRP_FRIENDLYNAME, into, size);
    }
    SetupDiDestroyDeviceInfoList(set);
}

/* Which of a Bluetooth device's two ports this is. Windows gives both the
 * same words ("Standard Serial over Bluetooth link"), and only one of them
 * reaches the device. That one says whose it is; the other says "incoming",
 * as Windows' own Bluetooth settings do. Short, and the part that differs
 * first: this is what a menu of ports shows. */
static void describe_bluetooth(const char *instance, srx_listed_port *p)
{
    int other_end = address_from_instance(instance, p->location, sizeof p->location);
    if (other_end == 0) snprintf(p->description, sizeof p->description, "Bluetooth (incoming)");
    if (other_end <= 0) return;
    bluetooth_name(p->location, p->product, sizeof p->product);
    if (p->product[0]) snprintf(p->description, sizeof p->description, "%s (Bluetooth)", p->product);
}

/* What the setup database knows of the device behind one COM port. What it
 * does not know stays as list_one left it. */
static void describe(HDEVINFO set, SP_DEVINFO_DATA *device, srx_listed_port *p)
{
    char text[512], instance[512], enumerator[64];
    size_t n;

    device_text(set, device, SPDRP_FRIENDLYNAME, text, sizeof text);
    if (text[0] == 0) device_text(set, device, SPDRP_DEVICEDESC, text, sizeof text);
    if (text[0]) {
        /* "USB Serial Device (COM3)": the name is told elsewhere */
        n = strlen(text);
        if (n > 3 && text[n - 1] == ')') {
            char *open = strrchr(text, '(');
            if (open != NULL && open > text + 1 && open[-1] == ' ' && has_nocase(open, p->name)) open[-1] = 0;
        }
        srxi_copy_text(p->description, sizeof p->description, text);
    }
    device_text(set, device, SPDRP_MFG, p->manufacturer, sizeof p->manufacturer);
    device_text(set, device, SPDRP_LOCATION_INFORMATION, p->location, sizeof p->location);
    device_text(set, device, SPDRP_ENUMERATOR_NAME, enumerator, sizeof enumerator);
    make_upper(enumerator);
    if (strcmp(enumerator, "USB") == 0 || strcmp(enumerator, "FTDIBUS") == 0) snprintf(p->transport, sizeof p->transport, "usb");
    else if (strncmp(enumerator, "BTH", 3) == 0) snprintf(p->transport, sizeof p->transport, "bluetooth");
    else if (strcmp(enumerator, "ACPI") == 0 || strcmp(enumerator, "PCI") == 0 || strcmp(enumerator, "ISAPNP") == 0 ||
             strcmp(enumerator, "MF") == 0 || strcmp(enumerator, "PCMCIA") == 0)
        snprintf(p->transport, sizeof p->transport, "native");
    else if (enumerator[0]) snprintf(p->transport, sizeof p->transport, "virtual");
    instance_text(set, device, instance, sizeof instance);
    if (strcmp(p->transport, "bluetooth") == 0) describe_bluetooth(instance, p);
    /* a Bluetooth port's "VID&0001..." is the radio's, not a USB device's */
    if (strcmp(p->transport, "usb") != 0) return;

    device_text(set, device, SPDRP_HARDWAREID, text, sizeof text);
    hex4_after(text, "VID", p->vendor_id, sizeof p->vendor_id);
    hex4_after(text, "PID", p->product_id, sizeof p->product_id);
    if (p->vendor_id[0] == 0) {
        hex4_after(instance, "VID", p->vendor_id, sizeof p->vendor_id);
        hex4_after(instance, "PID", p->product_id, sizeof p->product_id);
    }

    /* the name the device gives itself (a USB product string), and its
     * serial number. What a part of a device does not say, the whole may;
     * and nothing else above a port is asked: that is the hub it is plugged
     * into, and a board that has no number of its own, as most clones of an
     * Arduino, would be listed with the hub's. */
    device_property(set, device, &k_bus_reported_name, p->product, sizeof p->product);
    serial_from_instance(instance, p->serial_number, sizeof p->serial_number);
    while (is_part(instance) && (p->product[0] == 0 || p->serial_number[0] == 0)) {
        property_of(instance, &k_parent, text, sizeof text);
        srxi_copy_text(instance, sizeof instance, text);
        if (instance[0] == 0) break;
        if (p->product[0] == 0) property_of(instance, &k_bus_reported_name, p->product, sizeof p->product);
        if (p->serial_number[0] == 0) serial_from_instance(instance, p->serial_number, sizeof p->serial_number);
    }
}

/* The setup database's devices of one class, each matched to the port of
 * the list that has its name (a name is one device's, so no port is
 * described twice). */
static void describe_class(const GUID *class_guid, srx_listed_port *list, int count)
{
    HDEVINFO set = SetupDiGetClassDevsW(class_guid, NULL, NULL, DIGCF_PRESENT);
    SP_DEVINFO_DATA device;
    DWORD index;
    if (set == INVALID_HANDLE_VALUE) return;
    for (index = 0;; index++) {
        wchar_t wide[64];
        char name[64];
        DWORD size = sizeof wide - sizeof(wchar_t), type = 0;
        HKEY key;
        int i;
        memset(&device, 0, sizeof device);
        device.cbSize = sizeof device;
        if (!SetupDiEnumDeviceInfo(set, index, &device)) break;
        key = SetupDiOpenDevRegKey(set, &device, DICS_FLAG_GLOBAL, 0, DIREG_DEV, KEY_QUERY_VALUE);
        if (key == INVALID_HANDLE_VALUE) continue;
        memset(wide, 0, sizeof wide);
        if (RegQueryValueExW(key, L"PortName", NULL, &type, (LPBYTE)wide, &size) != ERROR_SUCCESS || type != REG_SZ) {
            RegCloseKey(key);
            continue;
        }
        RegCloseKey(key);
        utf8_from_wide(wide, name, sizeof name);
        make_upper(name);
        for (i = 0; i < count; i++) {
            if (strcmp(list[i].name, name) == 0) {
                describe(set, &device, &list[i]);
                break;
            }
        }
    }
    SetupDiDestroyDeviceInfoList(set);
}

/* The ports the system has now are the values of one registry key: the
 * device (\Device\Serial0) and the name it goes by (COM1). `each` is
 * called with both, as UTF-8. 1 if the key was read; 0 if there is no such
 * key (a machine that never had a port has none: no ports, no error); -1
 * if it could not be read, or not to its end. */
static int each_port(void (*each)(const char *device, const char *name, void *context), void *context)
{
    HKEY key;
    DWORD index;
    LONG result = RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"HARDWARE\\DEVICEMAP\\SERIALCOMM", 0, KEY_QUERY_VALUE, &key);
    if (result == ERROR_FILE_NOT_FOUND || result == ERROR_PATH_NOT_FOUND) return 0;
    if (result != ERROR_SUCCESS) return -1;
    for (index = 0;; index++) {
        wchar_t device[256], name[64];
        char device8[512], name8[128];
        DWORD device_size = (DWORD)(sizeof device / sizeof device[0]) - 1, name_size = sizeof name - sizeof(wchar_t), type = 0;
        memset(device, 0, sizeof device);
        memset(name, 0, sizeof name);
        result = RegEnumValueW(key, index, device, &device_size, NULL, &type, (LPBYTE)name, &name_size);
        if (result == ERROR_NO_MORE_ITEMS) break;
        if (result == ERROR_MORE_DATA) continue; /* longer than any port's name: that one is left out */
        if (result != ERROR_SUCCESS) {
            /* the others will not be told either, and the asking has no end */
            RegCloseKey(key);
            return -1;
        }
        if (type != REG_SZ) continue;
        utf8_from_wide(device, device8, sizeof device8);
        utf8_from_wide(name, name8, sizeof name8);
        make_upper(name8);
        if (name8[0]) each(device8, name8, context);
    }
    RegCloseKey(key);
    return 1;
}

typedef struct {
    srx_listed_port *list;
    int count;
    int room;
    int failed;
} listing;

/* One port of the registry's list. Until the setup database has its say,
 * what is known of it is the name of its device, which says a little: some
 * virtual ports are in no setup class, and this is all they ever get. */
static void list_one(const char *device, const char *name, void *context)
{
    listing *all = (listing *)context;
    srx_listed_port *p;
    int i;
    for (i = 0; i < all->count; i++) {
        if (strcmp(all->list[i].name, name) == 0) return;
    }
    p = one_more(&all->list, &all->count, &all->room);
    if (p == NULL) {
        all->failed = 1;
        return;
    }
    snprintf(p->name, sizeof p->name, "%.250s", name);
    srxi_copy_text(p->description, sizeof p->description, device);
    if (has_nocase(device, "USBSER") || has_nocase(device, "VCP") || has_nocase(device, "Silabser") ||
        has_nocase(device, "ProlificSerial") || has_nocase(device, "USBPDO"))
        snprintf(p->transport, sizeof p->transport, "usb");
    else if (has_nocase(device, "BthModem")) snprintf(p->transport, sizeof p->transport, "bluetooth");
    else if (has_nocase(device, "\\Device\\Serial")) snprintf(p->transport, sizeof p->transport, "native");
    else if (has_nocase(device, "com0com") || has_nocase(device, "VSerial")) snprintf(p->transport, sizeof p->transport, "virtual");
}

int srxi_native_list(srx_listed_port **list, char *why, size_t why_size)
{
    listing all;
    memset(&all, 0, sizeof all);
    *list = NULL;
    if (each_port(list_one, &all) < 0 || all.failed) {
        free(all.list);
        refuse(why, why_size, "the system would not list its serial ports");
        return -1;
    }
    if (all.count > 0) {
        describe_class(&k_class_ports, all.list, all.count);
        describe_class(&k_class_modem, all.list, all.count);
    }
    *list = all.list;
    return all.count;
}

static void stamp_one(const char *device, const char *name, void *context)
{
    unsigned *hash = (unsigned *)context;
    unsigned h = 2166136261u;
    for (; *device; device++) h = (h ^ (unsigned char)*device) * 16777619u;
    for (; *name; name++) h = (h ^ (unsigned char)*name) * 16777619u;
    /* summed, so the order the system lists them in does not matter */
    *hash += h;
}

unsigned srxi_native_list_stamp(void)
{
    unsigned hash = 1;
    each_port(stamp_one, &hash);
    return hash;
}

#else
/* ISO C does not allow an empty translation unit. */
typedef int srx_win_unused;
#endif /* _WIN32 */
