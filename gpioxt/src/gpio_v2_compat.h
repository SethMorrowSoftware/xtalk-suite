/*
 * gpio_v2_compat.h - the kernel's GPIO character-device interface, version
 * 2, for a build machine whose <linux/gpio.h> is older than it.
 *
 * WHY. lg (src/third_party/lg) talks to the kernel through the "v2" line
 * requests that Linux 5.10 added. The suite's 64-bit Linux libraries are
 * built in a manylinux_2_28 container so that they load on old systems,
 * and that container's kernel headers are 4.18's: no v2. The interface is
 * a fixed binary contract between a program and the kernel (struct layouts
 * and ioctl numbers that can never change), so it is restated here, and
 * used ONLY when the system header does not have it. A library built this
 * way and run on a kernel older than 5.10 gets ENOTTY or EINVAL from the
 * ioctl, and lg reports it as a failure to open or claim: the same thing
 * that would happen to a library built with new headers.
 *
 * HELD TRUE by tests/uapi_compat_test.c, which, on a machine whose header
 * DOES have v2, compiles this file under other names (GPX_COMPAT_CHECK) and
 * compares every size, offset and ioctl number with the kernel's own.
 *
 * CMakeLists.txt force-includes this file into lg's sources.
 */
#ifndef GPX_GPIO_V2_COMPAT_H
#define GPX_GPIO_V2_COMPAT_H

#include <linux/gpio.h>
#include <linux/ioctl.h>
#include <linux/types.h>

#if defined(GPX_COMPAT_CHECK)
    /* the test: everything under names of its own, beside the kernel's */
    #define GPX_N(name) gpx_compat_##name
    #define GPX_C(name) GPX_COMPAT_##name
    #define GPX_COMPAT_DEFINE 1
#elif !defined(GPIO_V2_GET_LINE_IOCTL)
    #define GPX_N(name) name
    #define GPX_C(name) name
    #define GPX_COMPAT_DEFINE 1
#endif

#if defined(GPX_COMPAT_DEFINE)

#define GPX_COMPAT_LINES_MAX 64
#define GPX_COMPAT_ATTRS_MAX 10
#define GPX_COMPAT_NAME_SIZE 32

#if !defined(GPX_COMPAT_CHECK)
    #define GPIO_V2_LINES_MAX GPX_COMPAT_LINES_MAX
    #define GPIO_V2_LINE_NUM_ATTRS_MAX GPX_COMPAT_ATTRS_MAX
#endif

enum GPX_N(gpio_v2_line_flag) {
    GPX_C(GPIO_V2_LINE_FLAG_USED) = 1 << 0,
    GPX_C(GPIO_V2_LINE_FLAG_ACTIVE_LOW) = 1 << 1,
    GPX_C(GPIO_V2_LINE_FLAG_INPUT) = 1 << 2,
    GPX_C(GPIO_V2_LINE_FLAG_OUTPUT) = 1 << 3,
    GPX_C(GPIO_V2_LINE_FLAG_EDGE_RISING) = 1 << 4,
    GPX_C(GPIO_V2_LINE_FLAG_EDGE_FALLING) = 1 << 5,
    GPX_C(GPIO_V2_LINE_FLAG_OPEN_DRAIN) = 1 << 6,
    GPX_C(GPIO_V2_LINE_FLAG_OPEN_SOURCE) = 1 << 7,
    GPX_C(GPIO_V2_LINE_FLAG_BIAS_PULL_UP) = 1 << 8,
    GPX_C(GPIO_V2_LINE_FLAG_BIAS_PULL_DOWN) = 1 << 9,
    GPX_C(GPIO_V2_LINE_FLAG_BIAS_DISABLED) = 1 << 10,
    GPX_C(GPIO_V2_LINE_FLAG_EVENT_CLOCK_REALTIME) = 1 << 11
};

struct GPX_N(gpio_v2_line_values) {
    __aligned_u64 bits;
    __aligned_u64 mask;
};

enum GPX_N(gpio_v2_line_attr_id) {
    GPX_C(GPIO_V2_LINE_ATTR_ID_FLAGS) = 1,
    GPX_C(GPIO_V2_LINE_ATTR_ID_OUTPUT_VALUES) = 2,
    GPX_C(GPIO_V2_LINE_ATTR_ID_DEBOUNCE) = 3
};

struct GPX_N(gpio_v2_line_attribute) {
    __u32 id;
    __u32 padding;
    union {
        __aligned_u64 flags;
        __aligned_u64 values;
        __u32 debounce_period_us;
    };
};

struct GPX_N(gpio_v2_line_config_attribute) {
    struct GPX_N(gpio_v2_line_attribute) attr;
    __aligned_u64 mask;
};

struct GPX_N(gpio_v2_line_config) {
    __aligned_u64 flags;
    __u32 num_attrs;
    __u32 padding[5];
    struct GPX_N(gpio_v2_line_config_attribute) attrs[GPX_COMPAT_ATTRS_MAX];
};

struct GPX_N(gpio_v2_line_request) {
    __u32 offsets[GPX_COMPAT_LINES_MAX];
    char consumer[GPX_COMPAT_NAME_SIZE];
    struct GPX_N(gpio_v2_line_config) config;
    __u32 num_lines;
    __u32 event_buffer_size;
    __u32 padding[5];
    __s32 fd;
};

struct GPX_N(gpio_v2_line_info) {
    char name[GPX_COMPAT_NAME_SIZE];
    char consumer[GPX_COMPAT_NAME_SIZE];
    __u32 offset;
    __u32 num_attrs;
    __aligned_u64 flags;
    struct GPX_N(gpio_v2_line_attribute) attrs[GPX_COMPAT_ATTRS_MAX];
    __u32 padding[4];
};

struct GPX_N(gpio_v2_line_event) {
    __aligned_u64 timestamp_ns;
    __u32 id;
    __u32 offset;
    __u32 seqno;
    __u32 line_seqno;
    __u32 padding[6];
};

#define GPX_COMPAT_GET_LINEINFO_IOCTL _IOWR(0xB4, 0x05, struct GPX_N(gpio_v2_line_info))
#define GPX_COMPAT_GET_LINE_IOCTL _IOWR(0xB4, 0x07, struct GPX_N(gpio_v2_line_request))
#define GPX_COMPAT_LINE_SET_CONFIG_IOCTL _IOWR(0xB4, 0x0D, struct GPX_N(gpio_v2_line_config))
#define GPX_COMPAT_LINE_GET_VALUES_IOCTL _IOWR(0xB4, 0x0E, struct GPX_N(gpio_v2_line_values))
#define GPX_COMPAT_LINE_SET_VALUES_IOCTL _IOWR(0xB4, 0x0F, struct GPX_N(gpio_v2_line_values))

#if !defined(GPX_COMPAT_CHECK)
    #define GPIO_V2_GET_LINEINFO_IOCTL GPX_COMPAT_GET_LINEINFO_IOCTL
    #define GPIO_V2_GET_LINE_IOCTL GPX_COMPAT_GET_LINE_IOCTL
    #define GPIO_V2_LINE_SET_CONFIG_IOCTL GPX_COMPAT_LINE_SET_CONFIG_IOCTL
    #define GPIO_V2_LINE_GET_VALUES_IOCTL GPX_COMPAT_LINE_GET_VALUES_IOCTL
    #define GPIO_V2_LINE_SET_VALUES_IOCTL GPX_COMPAT_LINE_SET_VALUES_IOCTL
#endif

#endif /* GPX_COMPAT_DEFINE */
#endif /* GPX_GPIO_V2_COMPAT_H */
