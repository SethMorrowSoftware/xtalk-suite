/*
 * cmx_exports.h - the shim's exports, declared as the engine's FFI sees them:
 * plain C. Shared by the smoke and fuzz tests; tools/check-shim-coverage.py
 * refuses an export missing from here.
 */
#ifndef CMX_EXPORTS_H
#define CMX_EXPORTS_H

extern int cmx_abi_version(void);
extern const char *cmx_version(void);
extern const char *cmx_last_error(void);
extern int cmx_text_length(const char *text);
extern int cmx_bytes(void);
extern int cmx_has_cameras(void);
extern int cmx_set_log_level(int level);
extern int cmx_permission(void);
extern int cmx_refresh(void);
extern int cmx_device_count(void);
extern const char *cmx_device_name(int device);
extern const char *cmx_device_id(int device);
extern int cmx_format_count(int device);
extern int cmx_format_number(int device, int format, int what);
extern const char *cmx_format_code(int device, int format);
extern int cmx_format_find(int device, int width, int height, int fps);
extern int cmx_open(int device, int format);
extern int cmx_open_sim(int width, int height, int fps, int live);
extern int cmx_close(int handle);
extern int cmx_close_all(void);
extern int cmx_open_count(void);
extern int cmx_is_valid(int handle);
extern int cmx_is_sim(int handle);
extern int cmx_number(int handle, int what);
extern int cmx_has_frame(int handle);
extern int cmx_grab(int handle);
extern double cmx_frame_count(int handle, int what);
extern const unsigned char *cmx_frame(int handle, int layout);
extern int cmx_set_view(int handle, int what, int value);
extern int cmx_view(int handle, int what);
extern int cmx_setting_query(int handle, int setting);
extern int cmx_setting_field(int what);
extern int cmx_setting_set(int handle, int setting, int value);
extern int cmx_setting_set_auto(int handle, int setting, int on);
extern int cmx_sim_advance(int handle, double milliseconds);
extern int cmx_sim_feed(int handle, const unsigned char *pixels, int length, int layout);

#endif
