/*
 * fuzz_test.c - random calls and random packets against the lanxt shim.
 *
 * A deterministic generator (one seed, one run) opens and closes loopback
 * contexts, starts and stops browses and announcements with good and bad
 * arguments, reads every list at indexes in and out of range, and throws
 * datagrams at the contexts' ports: random bytes, and DNS responses built
 * here whose counts, lengths, name pointers and record types are then
 * damaged. Nothing is asserted about answers: the test is that the run ends,
 * with no crash, no sanitizer report and no leak (it runs under ASan/UBSan
 * in CI, native-lanxt.yml), and that everything closes.
 *
 *   lanxt_fuzz            three seeds (ctest)
 *   lanxt_fuzz <seed>     one seed
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
    #define WIN32_LEAN_AND_MEAN
    #include <winsock2.h>
    #include <ws2tcpip.h>
    typedef SOCKET test_socket;
    #define TEST_NO_SOCKET INVALID_SOCKET
    #define test_close closesocket
#else
    #include <arpa/inet.h>
    #include <netinet/in.h>
    #include <sys/socket.h>
    #include <unistd.h>
    typedef int test_socket;
    #define TEST_NO_SOCKET (-1)
    #define test_close close
#endif

extern const char *lnx_library_version(void);
extern const char *lnx_last_error(void);
extern int lnx_text_length(const char *text);
extern int lnx_context_open(int mode);
extern void lnx_context_close(int handle);
extern int lnx_context_is_valid(int handle);
extern int lnx_context_open_count(void);
extern int lnx_loopback_port(int handle);
extern int lnx_interface_count(int handle);
extern const char *lnx_interface_address(int handle, int index);
extern const char *lnx_host_name(int handle);
extern int lnx_set_host_name(int handle, const char *name);
extern int lnx_set_ttl(int handle, int seconds);
extern int lnx_poll(int handle);
extern int lnx_browse_start(int handle, const char *type);
extern int lnx_browse_stop(int handle, const char *type);
extern int lnx_browse_types_start(int handle);
extern int lnx_browse_types_stop(int handle);
extern int lnx_type_count(int handle);
extern const char *lnx_type_name(int handle, int index);
extern int lnx_service_count(int handle);
extern int lnx_service_find(int handle, const char *name, const char *type);
extern int lnx_service_matches(int handle, int index, const char *type);
extern const char *lnx_service_name(int handle, int index);
extern const char *lnx_service_type(int handle, int index);
extern const char *lnx_service_host(int handle, int index);
extern int lnx_service_port(int handle, int index);
extern int lnx_service_address_count(int handle, int index);
extern const char *lnx_service_address(int handle, int index, int which);
extern int lnx_service_txt_count(int handle, int index);
extern const char *lnx_service_txt_key(int handle, int index, int which);
extern const char *lnx_service_txt_value(int handle, int index, int which);
extern int lnx_service_txt_value_length(int handle, int index, int which);
extern int lnx_resolve_start(int handle, const char *name);
extern int lnx_host_address_count(int handle, const char *name);
extern const char *lnx_host_address(int handle, const char *name, int which);
extern int lnx_announce_create(int handle, const char *name, const char *type, int port);
extern int lnx_announce_set_txt(int handle, int id, const char *key, const char *value,
                                int length);
extern int lnx_announce_start(int handle, int id);
extern int lnx_announce_stop(int handle, int id);
extern int lnx_event_next(int handle);
extern const char *lnx_event_name(int handle);
extern const char *lnx_event_type(int handle);

static uint32_t s_state;

static uint32_t rnd(void)
{
    s_state ^= s_state << 13;
    s_state ^= s_state >> 17;
    s_state ^= s_state << 5;
    return s_state;
}

static int pick(int n)
{
    return (int)(rnd() % (uint32_t)n);
}

static const char *const TYPES[] = {"_fz._tcp",        "_fz._udp",   "_other._tcp.local.",
                                    "_fz._tcp.local",  "bad",        "",
                                    "_x._y._tcp",      "_fz._TCP",   "_services._dns-sd._udp"};
static const char *const NAMES[] = {"One", "Two", "three three", "caf\xC3\xA9", "x", "", "a.b",
                                    "0123456789012345678901234567890123456789012345678901234567890123456789"};
static const char *const HOSTS[] = {"fz-host", "other.local", "a.b.local", "", "..", "fz-host.local."};

static unsigned s_sum;

static void touch(const char *text)
{
    s_sum += (unsigned)lnx_text_length(text);
}

static size_t put_name(uint8_t *out, const char *name)
{
    size_t n = 0;
    while (*name) {
        const char *dot = strchr(name, '.');
        size_t length = dot ? (size_t)(dot - name) : strlen(name);
        out[n++] = (uint8_t)length;
        memcpy(out + n, name, length);
        n += length;
        name += length;
        if (*name == '.')
            name++;
    }
    out[n++] = 0;
    return n;
}

static size_t put_record(uint8_t *out, const char *name, int type, uint32_t ttl,
                         const uint8_t *rdata, size_t rdata_length)
{
    size_t n = put_name(out, name);
    out[n++] = 0;
    out[n++] = (uint8_t)type;
    out[n++] = 0;
    out[n++] = 1;
    out[n++] = (uint8_t)(ttl >> 24);
    out[n++] = (uint8_t)(ttl >> 16);
    out[n++] = (uint8_t)(ttl >> 8);
    out[n++] = (uint8_t)ttl;
    out[n++] = (uint8_t)(rdata_length >> 8);
    out[n++] = (uint8_t)rdata_length;
    memcpy(out + n, rdata, rdata_length);
    return n + rdata_length;
}

/* A response, or a question, about _fz._tcp; then damage. */
static size_t build_packet(uint8_t *out)
{
    uint8_t rdata[300];
    char instance[120];
    size_t n = 12, r;
    uint32_t ttl = (uint32_t)pick(4) == 0 ? 0 : (uint32_t)(1 + pick(200));
    int damage;
    snprintf(instance, sizeof instance, "%s._fz._tcp.local", NAMES[pick(5)]);
    memset(out, 0, 12);
    if (pick(4) == 0) {
        /* a question */
        out[5] = 1;
        n += put_name(out + n, pick(2) ? "_fz._tcp.local" : "_services._dns-sd._udp.local");
        out[n++] = 0;
        out[n++] = (uint8_t)(pick(2) ? 12 : 255);
        out[n++] = (uint8_t)(pick(2) ? 0x80 : 0);
        out[n++] = 1;
    } else {
        out[2] = 0x84;
        out[7] = 4;
        r = put_name(rdata, instance);
        n += put_record(out + n, "_fz._tcp.local", 12, ttl, rdata, r);
        memset(rdata, 0, 6);
        rdata[5] = (uint8_t)pick(256);
        r = 6 + put_name(rdata + 6, "fz-host.local");
        n += put_record(out + n, instance, 33, ttl, rdata, r);
        r = 0;
        while (r < 40) {
            int len = pick(12);
            int i;
            rdata[r++] = (uint8_t)len;
            for (i = 0; i < len; i++)
                rdata[r++] = (uint8_t)(pick(3) ? 'a' + pick(26) : pick(2) ? '=' : pick(256));
        }
        n += put_record(out + n, instance, 16, ttl, rdata, r);
        rdata[0] = 127, rdata[1] = 0, rdata[2] = (uint8_t)pick(3), rdata[3] = (uint8_t)pick(256);
        if (pick(2))
            n += put_record(out + n, "fz-host.local", 1, ttl, rdata, 4);
        else {
            memset(rdata, 0, 16);
            rdata[15] = (uint8_t)pick(256);
            n += put_record(out + n, "fz-host.local", 28, ttl, rdata, 16);
        }
    }
    for (damage = pick(4); damage > 0; damage--) {
        switch (pick(5)) {
            case 0: out[pick((int)n)] = (uint8_t)pick(256); break;
            case 1: n = (size_t)pick((int)n + 1); if (n == 0) n = 1; break;
            case 2: out[4 + pick(8)] = (uint8_t)pick(256); break;            /* the counts */
            case 3: out[12 + pick((int)(n > 13 ? n - 12 : 1))] = (uint8_t)(0xC0 | pick(64)); break; /* a pointer */
            default: out[pick((int)n)] ^= (uint8_t)(1 << pick(8)); break;
        }
    }
    return n;
}

static unsigned run_seed(uint32_t seed)
{
    int handles[6] = {0, 0, 0, 0, 0, 0};
    int ids[6][4];
    uint8_t packet[1400];
    test_socket raw = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    int step;
    memset(ids, 0, sizeof ids);
    s_state = seed * 2654435761u + 1u;
    s_sum = 0;
    for (step = 0; step < 6000; step++) {
        int slot = pick(6), h = handles[slot], k = pick(4);
        switch (pick(24)) {
            case 0:
                if (!h)
                    handles[slot] = lnx_context_open(1);
                break;
            case 1:
                if (pick(6) == 0) { /* close, sometimes; the stale handle stays in use below */
                    lnx_context_close(h);
                    if (pick(2))
                        handles[slot] = 0;
                }
                break;
            case 2: (void)lnx_browse_start(h, TYPES[pick(9)]); break;
            case 3: (void)lnx_browse_stop(h, TYPES[pick(9)]); break;
            case 4: (void)lnx_browse_types_start(h); break;
            case 5: if (pick(4) == 0) (void)lnx_browse_types_stop(h); break;
            case 6: ids[slot][k] = lnx_announce_create(h, NAMES[pick(8)], TYPES[pick(9)], pick(70000) - 10); break;
            case 7: {
                char value[300];
                int length = pick(280) - 5, i;
                for (i = 0; i < 300; i++)
                    value[i] = (char)pick(256);
                (void)lnx_announce_set_txt(h, ids[slot][k], pick(5) ? "key" : pick(2) ? "k=" : "other",
                                           value, length);
                break;
            }
            case 8: (void)lnx_announce_start(h, ids[slot][k]); break;
            case 9: if (pick(3) == 0) (void)lnx_announce_stop(h, ids[slot][k]); break;
            case 10: (void)lnx_resolve_start(h, HOSTS[pick(6)]); break;
            case 11: (void)lnx_set_host_name(h, HOSTS[pick(6)]); break;
            case 12: (void)lnx_set_ttl(h, pick(5000) - 5); break;
            case 13:
            case 14:
            case 15: {
                int port = lnx_loopback_port(handles[pick(6)]);
                size_t length;
                struct sockaddr_in to;
                if (!port)
                    break;
                if (pick(5) == 0) {
                    length = (size_t)pick(200);
                    { size_t i; for (i = 0; i < length; i++) packet[i] = (uint8_t)pick(256); }
                } else {
                    length = build_packet(packet);
                }
                memset(&to, 0, sizeof to);
                to.sin_family = AF_INET;
                to.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
                to.sin_port = htons((unsigned short)port);
                (void)sendto(raw, (const char *)packet, (int)length, 0, (struct sockaddr *)&to, sizeof to);
                break;
            }
            case 16: {
                int index = pick(6) - 1, which = pick(5) - 1;
                touch(lnx_service_name(h, index));
                touch(lnx_service_type(h, index));
                touch(lnx_service_host(h, index));
                s_sum += (unsigned)lnx_service_port(h, index);
                s_sum += (unsigned)lnx_service_address_count(h, index);
                touch(lnx_service_address(h, index, which));
                s_sum += (unsigned)lnx_service_txt_count(h, index);
                touch(lnx_service_txt_key(h, index, which));
                {
                    int length = lnx_service_txt_value_length(h, index, which), i;
                    const char *value = lnx_service_txt_value(h, index, which);
                    for (i = 0; i < length; i++)
                        s_sum += (unsigned char)value[i];
                }
                s_sum += (unsigned)lnx_service_find(h, NAMES[pick(8)], TYPES[pick(9)]);
                s_sum += (unsigned)lnx_service_count(h);
                s_sum += (unsigned)lnx_service_matches(h, index, TYPES[pick(9)]);
                break;
            }
            case 17:
                touch(lnx_type_name(h, pick(4) - 1));
                s_sum += (unsigned)lnx_type_count(h);
                touch(lnx_host_address(h, HOSTS[pick(6)], pick(4) - 1));
                s_sum += (unsigned)lnx_host_address_count(h, HOSTS[pick(6)]);
                touch(lnx_interface_address(h, pick(3) - 1));
                s_sum += (unsigned)lnx_interface_count(h);
                touch(lnx_host_name(h));
                break;
            case 18:
                while (lnx_event_next(h)) {
                    touch(lnx_event_name(h));
                    touch(lnx_event_type(h));
                }
                break;
            default: {
                int i;
                for (i = 0; i < 6; i++)
                    (void)lnx_poll(handles[i]);
                break;
            }
        }
        touch(lnx_last_error());
    }
    for (step = 0; step < 6; step++)
        lnx_context_close(handles[step]);
    if (raw != TEST_NO_SOCKET)
        test_close(raw);
    if (lnx_context_open_count() != 0) {
        printf("lanxt fuzz: seed %u left %d context(s) open\n", (unsigned)seed, lnx_context_open_count());
        exit(1);
    }
    return s_sum;
}

int main(int argc, char **argv)
{
    unsigned sum = 0;
    /* Opening the first context starts the platform's sockets (Windows). */
    lnx_context_close(lnx_context_open(1));
    if (argc > 1) {
        sum = run_seed((uint32_t)strtoul(argv[1], NULL, 10));
        printf("lanxt fuzz: seed %s ended (%s)\n", argv[1], lnx_library_version());
        return 0;
    }
    sum += run_seed(1);
    sum += run_seed(2);
    sum += run_seed(3);
    (void)sum;
    printf("lanxt fuzz: 3 seeds ended (%s)\n", lnx_library_version());
    return 0;
}
