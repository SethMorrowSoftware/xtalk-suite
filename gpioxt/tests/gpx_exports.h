/*
 * gpx_exports.h - the shim's exports, declared as the engine's FFI sees them:
 * plain C. Shared by the smoke and fuzz tests; tools/check-shim-coverage.py
 * refuses an export missing from here.
 */
#ifndef GPX_EXPORTS_H
#define GPX_EXPORTS_H

extern int gpx_abi_version(void);
extern const char *gpx_library_version(void);
extern const char *gpx_last_error(void);
extern int gpx_text_length(const char *text);
extern int gpx_has_hardware(void);
extern int gpx_chip_open(int device);
extern int gpx_chip_open_sim(int lines);
extern void gpx_close(int handle);
extern int gpx_is_valid(int handle);
extern int gpx_open_count(void);
extern int gpx_kind(int handle);
extern int gpx_is_sim(int handle);
extern int gpx_chip_lines(int handle);
extern const char *gpx_chip_text(int handle, int which);
extern const char *gpx_line_text(int handle, int gpio, int which);
extern int gpx_line_mode(int handle, int gpio);
extern int gpx_claim_input(int handle, int gpio, int pull);
extern int gpx_claim_output(int handle, int gpio, int level);
extern int gpx_claim_alert(int handle, int gpio, int edge, int pull);
extern int gpx_release(int handle, int gpio);
extern int gpx_read(int handle, int gpio);
extern int gpx_write(int handle, int gpio, int level);
extern int gpx_set_debounce(int handle, int gpio, int microseconds);
extern int gpx_set_watchdog(int handle, int gpio, int microseconds);
extern int gpx_pwm(int handle, int gpio, double frequency, double duty);
extern int gpx_servo(int handle, int gpio, int width);
extern int gpx_pulse(int handle, int gpio, int on, int off, int cycles);
extern int gpx_tx_stop(int handle, int gpio);
extern int gpx_tx_busy(int handle, int gpio);
extern int gpx_event_count(int handle);
extern int gpx_event_next(int handle);
extern int gpx_event_gpio(int handle);
extern int gpx_event_level(int handle);
extern double gpx_event_time(int handle);
extern double gpx_events_dropped(int handle);
extern int gpx_sim_drive(int handle, int gpio, int level);
extern int gpx_sim_advance(int handle, double microseconds);
extern double gpx_sim_value(int handle, int gpio, int which);
extern const unsigned char *gpx_bytes(void);
extern int gpx_bytes_length(void);
extern int gpx_i2c_open(int bus, int address);
extern int gpx_i2c_open_sim(int address);
extern int gpx_i2c_read_byte(int handle, int reg);
extern int gpx_i2c_write_byte(int handle, int reg, int value);
extern int gpx_i2c_read_word(int handle, int reg);
extern int gpx_i2c_write_word(int handle, int reg, int value);
extern int gpx_i2c_read(int handle, int reg, int count);
extern int gpx_i2c_write(int handle, int reg, const unsigned char *bytes, int count);
extern int gpx_spi_open(int device, int channel, int baud, int mode);
extern int gpx_spi_open_sim(void);
extern int gpx_spi_transfer(int handle, const unsigned char *bytes, int count);

#endif
