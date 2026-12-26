/*
 * srx_exports.h - the shim's exports, declared as the engine's FFI sees them:
 * plain C. Shared by the smoke and fuzz tests; tools/check-shim-coverage.py
 * refuses an export missing from here.
 */
#ifndef SRX_EXPORTS_H
#define SRX_EXPORTS_H

extern int srx_abi_version(void);
extern const char *srx_library_version(void);
extern const char *srx_last_error(void);
extern int srx_text_length(const char *text);
extern const char *srx_text(void);
extern int srx_text_size(void);
extern const unsigned char *srx_bytes(void);
extern int srx_bytes_length(void);
extern const char *srx_ports_text(void);
extern const char *srx_ports_find(const char *part);
extern int srx_ports_changed(void);
extern const char *srx_sim_ports_text(void);
extern int srx_port_known(const char *name);
extern const char *srx_port_info(const char *name, int which);
extern int srx_open(const char *name, int baud);
extern void srx_close(int handle);
extern int srx_close_all(void);
extern int srx_is_valid(int handle);
extern int srx_open_count(void);
extern const char *srx_open_text(void);
extern const char *srx_name(int handle);
extern int srx_set_baud(int handle, int baud);
extern int srx_set_format(int handle, int data_bits, int parity, int stop_bits);
extern int srx_set_flow(int handle, int flow);
extern int srx_setting(int handle, int which);
extern int srx_set_buffers(int handle, int receive_bytes, int send_bytes);
extern int srx_available(int handle);
extern int srx_read(int handle, int max);
extern int srx_read_text(int handle);
extern int srx_set_line_ending(int handle, const unsigned char *bytes, int count);
extern int srx_line_count(int handle);
extern int srx_read_line(int handle, int as_bytes);
extern int srx_discard(int handle, int which);
extern int srx_write(int handle, const unsigned char *bytes, int count);
extern int srx_write_pending(int handle);
extern int srx_set_signal(int handle, int which, int on);
extern int srx_send_break(int handle, int milliseconds);
extern int srx_signals(int handle);
extern int srx_event_count(int handle);
extern int srx_event_next(int handle);
extern int srx_event_kind(int handle);
extern int srx_event_value(int handle);
extern double srx_event_time(int handle);
extern double srx_events_dropped(int handle);
extern double srx_status(int handle, int which);
extern const char *srx_lost_reason(int handle);
extern int srx_sim_step(int handle, double milliseconds);
extern int srx_sim_inject(int handle, int what, int value);

#endif
