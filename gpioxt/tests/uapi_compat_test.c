/*
 * uapi_compat_test.c - holds src/gpio_v2_compat.h to the kernel's own header.
 *
 * Built only where <linux/gpio.h> has the v2 interface (CMakeLists.txt
 * checks). The compat header is compiled here under names of its own
 * (GPX_COMPAT_CHECK) and every size, member offset, flag value and ioctl
 * number is compared with the kernel's. A wrong layout in the compat header
 * would otherwise be a library that builds, loads and gets EINVAL from
 * every claim on a real board.
 */
#include <linux/gpio.h>
#define GPX_COMPAT_CHECK 1
#include "gpio_v2_compat.h"

#include <stddef.h>
#include <stdio.h>

static int failures = 0;

#define SAME(what, a, b) \
    do { \
        if ((unsigned long)(a) != (unsigned long)(b)) { \
            printf("FAIL %s: compat %lu, kernel %lu\n", what, (unsigned long)(a), (unsigned long)(b)); \
            failures++; \
        } \
    } while (0)

#define SIZE(name) SAME("sizeof " #name, sizeof(struct gpx_compat_##name), sizeof(struct name))
#define OFFSET(name, member) \
    SAME(#name "." #member, offsetof(struct gpx_compat_##name, member), offsetof(struct name, member))
#define VALUE(name) SAME(#name, GPX_COMPAT_##name, name)

int main(void)
{
    SIZE(gpio_v2_line_values);
    OFFSET(gpio_v2_line_values, bits);
    OFFSET(gpio_v2_line_values, mask);
    SIZE(gpio_v2_line_attribute);
    OFFSET(gpio_v2_line_attribute, id);
    OFFSET(gpio_v2_line_attribute, flags);
    OFFSET(gpio_v2_line_attribute, values);
    OFFSET(gpio_v2_line_attribute, debounce_period_us);
    SIZE(gpio_v2_line_config_attribute);
    OFFSET(gpio_v2_line_config_attribute, attr);
    OFFSET(gpio_v2_line_config_attribute, mask);
    SIZE(gpio_v2_line_config);
    OFFSET(gpio_v2_line_config, flags);
    OFFSET(gpio_v2_line_config, num_attrs);
    OFFSET(gpio_v2_line_config, attrs);
    SIZE(gpio_v2_line_request);
    OFFSET(gpio_v2_line_request, offsets);
    OFFSET(gpio_v2_line_request, consumer);
    OFFSET(gpio_v2_line_request, config);
    OFFSET(gpio_v2_line_request, num_lines);
    OFFSET(gpio_v2_line_request, event_buffer_size);
    OFFSET(gpio_v2_line_request, fd);
    SIZE(gpio_v2_line_info);
    OFFSET(gpio_v2_line_info, name);
    OFFSET(gpio_v2_line_info, consumer);
    OFFSET(gpio_v2_line_info, offset);
    OFFSET(gpio_v2_line_info, num_attrs);
    OFFSET(gpio_v2_line_info, flags);
    OFFSET(gpio_v2_line_info, attrs);
    SIZE(gpio_v2_line_event);
    OFFSET(gpio_v2_line_event, timestamp_ns);
    OFFSET(gpio_v2_line_event, id);
    OFFSET(gpio_v2_line_event, offset);
    OFFSET(gpio_v2_line_event, seqno);
    OFFSET(gpio_v2_line_event, line_seqno);

    VALUE(GPIO_V2_LINE_FLAG_USED);
    VALUE(GPIO_V2_LINE_FLAG_ACTIVE_LOW);
    VALUE(GPIO_V2_LINE_FLAG_INPUT);
    VALUE(GPIO_V2_LINE_FLAG_OUTPUT);
    VALUE(GPIO_V2_LINE_FLAG_EDGE_RISING);
    VALUE(GPIO_V2_LINE_FLAG_EDGE_FALLING);
    VALUE(GPIO_V2_LINE_FLAG_OPEN_DRAIN);
    VALUE(GPIO_V2_LINE_FLAG_OPEN_SOURCE);
    VALUE(GPIO_V2_LINE_FLAG_BIAS_PULL_UP);
    VALUE(GPIO_V2_LINE_FLAG_BIAS_PULL_DOWN);
    VALUE(GPIO_V2_LINE_FLAG_BIAS_DISABLED);
    VALUE(GPIO_V2_LINE_FLAG_EVENT_CLOCK_REALTIME);
    VALUE(GPIO_V2_LINE_ATTR_ID_FLAGS);
    VALUE(GPIO_V2_LINE_ATTR_ID_OUTPUT_VALUES);
    VALUE(GPIO_V2_LINE_ATTR_ID_DEBOUNCE);
    SAME("GPIO_V2_LINES_MAX", GPX_COMPAT_LINES_MAX, GPIO_V2_LINES_MAX);
    SAME("GPIO_V2_LINE_NUM_ATTRS_MAX", GPX_COMPAT_ATTRS_MAX, GPIO_V2_LINE_NUM_ATTRS_MAX);
    SAME("GPIO_V2_GET_LINEINFO_IOCTL", GPX_COMPAT_GET_LINEINFO_IOCTL, GPIO_V2_GET_LINEINFO_IOCTL);
    SAME("GPIO_V2_GET_LINE_IOCTL", GPX_COMPAT_GET_LINE_IOCTL, GPIO_V2_GET_LINE_IOCTL);
    SAME("GPIO_V2_LINE_SET_CONFIG_IOCTL", GPX_COMPAT_LINE_SET_CONFIG_IOCTL, GPIO_V2_LINE_SET_CONFIG_IOCTL);
    SAME("GPIO_V2_LINE_GET_VALUES_IOCTL", GPX_COMPAT_LINE_GET_VALUES_IOCTL, GPIO_V2_LINE_GET_VALUES_IOCTL);
    SAME("GPIO_V2_LINE_SET_VALUES_IOCTL", GPX_COMPAT_LINE_SET_VALUES_IOCTL, GPIO_V2_LINE_SET_VALUES_IOCTL);

    if (failures) {
        printf("uapi_compat_test: %d difference(s) from the kernel's header\n", failures);
        return 1;
    }
    printf("uapi_compat_test: OK - the compat header matches <linux/gpio.h>\n");
    return 0;
}
