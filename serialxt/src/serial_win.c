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
 * stack's thread, and 25 milliseconds. Then it asks the port what happened
 * (ClearCommError: the errors since the last ask and how much waits each
 * way), reads what waits (the read timeouts are set so that a read returns
 * at once with what there is), starts the next write, reads the lines, and
 * reports. The 25 milliseconds are there because some drivers miss an
 * event now and then: nothing waits longer than that for one.
 *
 * ClearCommError tells AND FORGETS the errors, so only the port's thread
 * calls it: a second caller would swallow what the first should report.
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

#define SRX_TICK_MS 25
#define SRX_TICK_US 25000.0
#define SRX_GOODBYE_MS 1000
#define SRX_IN_CHUNK 16384
#define SRX_OUT_CHUNK 4096

/* Chunks started in one turn of the thread, so that a fast device does not
 * keep it from its other work. */
#define SRX_WRITES_A_TURN 16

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
    char name[256];
    /* the stack's thread only (under the lock) */
    srx_settings set;
    int dtr;
    int rts;
    /* under the lock */
    int stop;
    int drop_held;         /* the stack threw its input away: so goes what this thread holds */
    double break_until_us; /* a timed break ends then; 0 = none */
    size_t out_waiting;    /* what the system held of the output, when the thread last asked */
    /* the port's thread only */
    unsigned char in[SRX_IN_CHUNK];
    size_t held_at; /* bytes read from the device that the shim had no room for yet: */
    size_t held;    /* where they start in `in`, and how many */
    unsigned char out[SRX_OUT_CHUNK];
    DWORD event_mask;
    int waiting; /* a WaitCommEvent is on its way */
    int writing; /* a WriteFile is on its way */
    unsigned write_generation;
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
        words = "the device is busy";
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

int srxi_native_signals(srx_native *native) { return read_signals(native->h); }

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

int srxi_native_break(srx_native *native, int on, int milliseconds, char *why, size_t why_size)
{
    char words[64];
    if (!(on ? SetCommBreak(native->h) : ClearCommBreak(native->h))) {
        system_words(GetLastError(), words, sizeof words);
        return refuse(why, why_size, "the port would not %s a break (%s)", on ? "send" : "end", words);
    }
    native->break_until_us = (on && milliseconds > 0) ? srxi_monotonic_us() + milliseconds * 1000.0 : 0.0;
    if (native->break_until_us > 0) srxi_native_wake(native);
    return 1;
}

void srxi_native_discard(srx_native *native, int input, int output)
{
    DWORD what = 0;
    if (input) {
        what |= PURGE_RXCLEAR;
        native->drop_held = 1;
    }
    /* PURGE_TXABORT ends the write the thread has on its way; the shim has
     * already turned its generation, so that write's count is not taken
     * off the new queue */
    if (output) what |= PURGE_TXABORT | PURGE_TXCLEAR;
    if (what) PurgeComm(native->h, what);
}

size_t srxi_native_out_waiting(srx_native *native) { return native->out_waiting; }

void srxi_native_wake(srx_native *native) { SetEvent(native->wake); }

/* ------------------------------------------------------------------------- */
/* the port's thread                                                          */
/* ------------------------------------------------------------------------- */

/* Hands the shim the bytes this thread is holding, as far as it has room.
 * Lock held. */
static void offer_held(srx_native *n)
{
    size_t took;
    if (n->drop_held) {
        n->drop_held = 0;
        n->held = 0;
    }
    if (n->held == 0) return;
    took = srxi_rx_deliver(n->port, n->in + n->held_at, n->held);
    n->held_at += took;
    n->held -= took;
}

/* The write on its way came to an end: counts off what it sent. */
static void finish_write(srx_native *n)
{
    DWORD wrote = 0;
    GetOverlappedResult(n->h, &n->ov_write, &wrote, FALSE);
    n->writing = 0;
    if (wrote > 0) {
        srxi_lock();
        srxi_tx_done(n->port, (size_t)wrote, n->write_generation);
        srxi_unlock();
    }
}

/* Starts sending what the stack has queued, a chunk at a time, until a
 * chunk does not finish at once (then `writing` is set and its event will
 * say when) or there is no more. */
static void start_writes(srx_native *n)
{
    int turn;
    for (turn = 0; turn < SRX_WRITES_A_TURN && !n->writing; turn++) {
        unsigned generation = 0;
        size_t count;
        DWORD wrote = 0;
        srxi_lock();
        count = srxi_tx_peek(n->port, n->out, sizeof n->out, &generation);
        srxi_unlock();
        if (count == 0) return;
        memset(&n->ov_write, 0, sizeof n->ov_write);
        n->ov_write.hEvent = n->ev_write;
        ResetEvent(n->ev_write);
        n->write_generation = generation;
        if (WriteFile(n->h, n->out, (DWORD)count, &wrote, &n->ov_write)) {
            if (wrote > 0) {
                srxi_lock();
                srxi_tx_done(n->port, (size_t)wrote, generation);
                srxi_unlock();
            } else {
                return; /* took nothing and said so at once: ask again later */
            }
        } else if (GetLastError() == ERROR_IO_PENDING) {
            n->writing = 1;
        } else {
            return; /* the next look at the port says whether it is gone */
        }
    }
}

/* One look at the port and everything that follows from it. 0 (with the
 * reason in `lost`) if the device is gone. */
static int service(srx_native *n, char *lost, size_t lost_size)
{
    char words[64];
    COMSTAT stat;
    DWORD errors = 0, waiting_in;
    size_t space = 0;
    int signals, full = 0, turns;

    memset(&stat, 0, sizeof stat);
    if (!ClearCommError(n->h, &errors, &stat)) {
        system_words(GetLastError(), words, sizeof words);
        snprintf(lost, lost_size, "the device was disconnected (%s)", words);
        return 0;
    }
    waiting_in = stat.cbInQue;

    /* in: with these timeouts a read returns at once with what there is */
    for (turns = 0; turns < 64; turns++) {
        DWORD got = 0, want;
        srxi_lock();
        offer_held(n);
        space = n->held > 0 ? 0 : srxi_rx_space(n->port);
        srxi_unlock();
        if (waiting_in == 0) break;
        if (space == 0) {
            full = 1;
            break;
        }
        want = waiting_in < sizeof n->in ? waiting_in : (DWORD)sizeof n->in;
        if (want > space) want = (DWORD)space;
        memset(&n->ov_read, 0, sizeof n->ov_read);
        n->ov_read.hEvent = n->ev_read;
        ResetEvent(n->ev_read);
        if (!ReadFile(n->h, n->in, want, &got, &n->ov_read)) {
            if (GetLastError() != ERROR_IO_PENDING) break; /* the next look says whether it is gone */
            if (!GetOverlappedResult(n->h, &n->ov_read, &got, TRUE)) break;
        }
        if (got == 0) break;
        {
            size_t took;
            srxi_lock();
            took = srxi_rx_deliver(n->port, n->in, (size_t)got);
            srxi_unlock();
            n->held_at = took;
            n->held = (size_t)got - took;
        }
        waiting_in -= got < waiting_in ? got : waiting_in;
    }
    if (n->held > 0) full = 1;

    /* out */
    if (n->writing && WaitForSingleObject(n->ev_write, 0) == WAIT_OBJECT_0) finish_write(n);
    start_writes(n);

    signals = read_signals(n->h);
    srxi_lock();
    if (signals >= 0) srxi_report_signals(n->port, signals);
    srxi_report_errors(n->port, (errors & CE_FRAME) ? 1 : 0, (errors & CE_RXPARITY) ? 1 : 0,
                       ((errors & CE_OVERRUN) ? 1 : 0) + ((errors & CE_RXOVER) ? 1 : 0), (errors & CE_BREAK) ? 1 : 0);
    if (full && srxi_rx_space(n->port) == 0) srxi_report_full(n->port);
    /* what the system held when this look began; a chunk started since is
     * still counted in the shim's own queue until its write ends */
    n->out_waiting = n->writing ? 0 : (size_t)stat.cbOutQue;
    if (!n->writing && stat.cbOutQue == 0 && srxi_tx_waiting(n->port) == 0) srxi_report_sent(n->port);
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
        if (WaitForSingleObject(n->ev_write, 2000) == WAIT_OBJECT_0) finish_write(n);
        else clean = 0;
    }
    if (n->waiting) {
        if (WaitForSingleObject(n->ev_event, 2000) == WAIT_OBJECT_0) n->waiting = 0;
        else clean = 0;
    }
    return clean;
}

/* The port is being closed with bytes still to send: send them, for a
 * second at most. A script that writes and then closes means them to go. */
static void goodbye(srx_native *n)
{
    ULONGLONG deadline = GetTickCount64() + SRX_GOODBYE_MS;
    for (;;) {
        COMSTAT stat;
        DWORD errors = 0;
        size_t left;
        if (n->writing && WaitForSingleObject(n->ev_write, 2) == WAIT_OBJECT_0) finish_write(n);
        if (!n->writing) start_writes(n);
        srxi_lock();
        left = srxi_tx_waiting(n->port);
        srxi_unlock();
        memset(&stat, 0, sizeof stat);
        if (!ClearCommError(n->h, &errors, &stat)) return;
        if (left == 0 && !n->writing && stat.cbOutQue == 0) return;
        if (GetTickCount64() >= deadline) return;
        if (!n->writing) Sleep(2);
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
        DWORD count = 0, timeout = SRX_TICK_MS, result;
        double break_until, now;
        int stop, woke_for_event = 0;

        srxi_lock();
        stop = n->stop;
        break_until = n->break_until_us;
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
        now = srxi_monotonic_us();
        if (break_until > 0) {
            double left_ms = (break_until - now) / 1000.0;
            if (left_ms < 0) left_ms = 0;
            if (left_ms < (double)timeout) timeout = (DWORD)left_ms + 1;
        }
        if (!woke_for_event) {
            handles[count++] = n->wake;
            if (n->waiting) handles[count++] = n->ev_event;
            if (n->writing) handles[count++] = n->ev_write;
            result = WaitForMultipleObjects(count, handles, FALSE, timeout);
            if (result == WAIT_FAILED) Sleep(5);
        }
        if (n->waiting && WaitForSingleObject(n->ev_event, 0) == WAIT_OBJECT_0) {
            DWORD ignored = 0;
            GetOverlappedResult(n->h, &n->ov_event, &ignored, FALSE);
            n->waiting = 0;
        }

        now = srxi_monotonic_us();
        if (break_until > 0 && now >= break_until) {
            ClearCommBreak(n->h);
            srxi_lock();
            if (n->break_until_us == break_until) {
                n->break_until_us = 0.0;
                srxi_report_break_ended(n->port);
            }
            srxi_unlock();
        }
        /* A wake, an event and a finished write all ask for a look now; with
         * none of them, one look a tick. */
        if (!service(n, lost, sizeof lost)) {
            gone = 1;
            break;
        }
    }
    if (gone) {
        if (!call_off(n)) n->stuck = 1;
        srxi_lock();
        offer_held(n);
        srxi_report_lost(n->port, lost);
        srxi_unlock();
        return 0;
    }
    goodbye(n);
    if (!call_off(n)) n->stuck = 1;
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
    size_t i, length = strlen(canonical);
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
    snprintf(n->name, sizeof n->name, "%s", canonical);

    /* \\.\COM10 is the only spelling that opens every COM port */
    if (length > 200) length = 200;
    path[0] = L'\\';
    path[1] = L'\\';
    path[2] = L'.';
    path[3] = L'\\';
    for (i = 0; i < length; i++) path[4 + i] = (wchar_t)(unsigned char)canonical[i];
    path[4 + length] = 0;

    n->h = CreateFileW(path, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, NULL);
    if (n->h == INVALID_HANDLE_VALUE) {
        error = GetLastError();
        if (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND || error == ERROR_INVALID_NAME ||
            error == ERROR_BAD_PATHNAME) {
            refuse(why, why_size, "there is no serial port named %s", canonical);
        } else if (error == ERROR_ACCESS_DENIED || error == ERROR_SHARING_VIOLATION) {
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

static void utf8_from_wide(const wchar_t *wide, char *into, size_t size)
{
    into[0] = 0;
    if (wide == NULL || size == 0) return;
    if (WideCharToMultiByte(CP_UTF8, 0, wide, -1, into, (int)size, NULL, NULL) == 0) {
        /* too long for the room: as much of it as fits, cut at a character */
        size_t length = wcslen(wide);
        while (length > 0) {
            int made = WideCharToMultiByte(CP_UTF8, 0, wide, (int)length, into, (int)size - 1, NULL, NULL);
            if (made > 0) {
                into[made] = 0;
                return;
            }
            length--;
        }
        into[0] = 0;
    }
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

/* A text property of a device, as UTF-8; empty if it has none. */
static void device_text(HDEVINFO set, SP_DEVINFO_DATA *device, DWORD property, char *into, size_t size)
{
    wchar_t wide[512];
    DWORD type = 0;
    into[0] = 0;
    memset(wide, 0, sizeof wide);
    if (!SetupDiGetDeviceRegistryPropertyW(set, device, property, &type, (PBYTE)wide, sizeof wide - sizeof(wchar_t), NULL))
        return;
    if (type != REG_SZ && type != REG_MULTI_SZ) return;
    utf8_from_wide(wide, into, size); /* of a list, the first */
}

/* A device's instance id, as UTF-8; empty if the system will not say. */
static void instance_text(HDEVINFO set, SP_DEVINFO_DATA *device, char *into, size_t size)
{
    wchar_t wide[512];
    into[0] = 0;
    memset(wide, 0, sizeof wide);
    if (SetupDiGetDeviceInstanceIdW(set, device, wide, (DWORD)(sizeof wide / sizeof wide[0]) - 1, NULL))
        utf8_from_wide(wide, into, size);
}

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
    wchar_t wide[512];
    DEVPROPTYPE kind = 0;
    size_t n;

    device_text(set, device, SPDRP_FRIENDLYNAME, text, sizeof text);
    if (text[0] == 0) device_text(set, device, SPDRP_DEVICEDESC, text, sizeof text);
    if (text[0]) {
        /* "USB Serial Device (COM3)": the name is told elsewhere */
        n = strlen(text);
        if (n > 3 && text[n - 1] == ')') {
            char *open = strrchr(text, '(');
            if (open != NULL && open > text && open[-1] == ' ' && has_nocase(open, p->name)) open[-1] = 0;
        }
        snprintf(p->description, sizeof p->description, "%.250s", text);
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

    /* the name the device gives itself (a USB product string) */
    memset(wide, 0, sizeof wide);
    if (SetupDiGetDevicePropertyW(set, device, &k_bus_reported_name, &kind, (PBYTE)wide, sizeof wide - sizeof(wchar_t), NULL, 0) &&
        kind == DEVPROP_TYPE_STRING)
        utf8_from_wide(wide, p->product, sizeof p->product);

    device_text(set, device, SPDRP_HARDWAREID, text, sizeof text);
    hex4_after(text, "VID", p->vendor_id, sizeof p->vendor_id);
    hex4_after(text, "PID", p->product_id, sizeof p->product_id);
    if (p->vendor_id[0] == 0) {
        hex4_after(instance, "VID", p->vendor_id, sizeof p->vendor_id);
        hex4_after(instance, "PID", p->product_id, sizeof p->product_id);
    }
    serial_from_instance(instance, p->serial_number, sizeof p->serial_number);
    if (p->serial_number[0] == 0) {
        /* one function of a device with several (MI_00): the number is its parent's */
        kind = 0;
        memset(wide, 0, sizeof wide);
        if (SetupDiGetDevicePropertyW(set, device, &k_parent, &kind, (PBYTE)wide, sizeof wide - sizeof(wchar_t), NULL, 0) &&
            kind == DEVPROP_TYPE_STRING) {
            utf8_from_wide(wide, instance, sizeof instance);
            if (has_nocase(instance, "USB\\VID_")) serial_from_instance(instance, p->serial_number, sizeof p->serial_number);
        }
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
 * if it could not be read. */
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
        if (result != ERROR_SUCCESS || type != REG_SZ) continue;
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
    snprintf(p->description, sizeof p->description, "%.250s", device);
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
