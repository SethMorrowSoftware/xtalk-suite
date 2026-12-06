/*
 * smoke_test.c - the runtime test of the lanxt shim.
 *
 * Links against the lanxt library and drives it through the same C entry
 * points the LCB binding calls. Most of it runs on LOOPBACK contexts (mode
 * 1): real UDP sockets on 127.0.0.1 and the same packet code as the network
 * kind, with no network needed, so it gives the same answer on a laptop, in
 * a container and on a CI runner. It proves what a compile cannot: that a
 * service one context announces is found by another with its host, port,
 * address and TXT entries whole; that a late joiner finds it by asking; that
 * a change, a goodbye and a silent disappearance each become the event the
 * docs promise; that packets from a third party (built here by hand) are
 * read, and damaged ones are survived; and that a stale handle is harmless.
 *
 * The last section opens a NETWORK context and tries real multicast. A
 * machine with no network, or one that drops multicast, is not a failure:
 * the section prints what it saw. Set LANXT_REQUIRE_NETWORK=1 to make it one.
 *
 * EVERY export of src/lan_shim.c is called here: tools/check-shim-coverage.py
 * refuses an export this file never calls.
 *
 * Enable with -DLANXT_BUILD_TESTS=ON, then run `ctest` (or the binary).
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
    #define WIN32_LEAN_AND_MEAN
    #include <winsock2.h>
    #include <ws2tcpip.h>
    #include <windows.h>
    typedef SOCKET test_socket;
    #define TEST_NO_SOCKET INVALID_SOCKET
    #define test_close closesocket
    static void sleep_ms(int ms) { Sleep((DWORD)ms); }
#else
    #include <arpa/inet.h>
    #include <netinet/in.h>
    #include <sys/socket.h>
    #include <time.h>
    #include <unistd.h>
    typedef int test_socket;
    #define TEST_NO_SOCKET (-1)
    #define test_close close
    static void sleep_ms(int ms)
    {
        struct timespec t;
        t.tv_sec = ms / 1000;
        t.tv_nsec = (long)(ms % 1000) * 1000000L;
        nanosleep(&t, NULL);
    }
#endif

/* The shim's exports, declared as the engine's FFI sees them: plain C. */
extern int lnx_abi_version(void);
extern const char *lnx_library_version(void);
extern const char *lnx_last_error(void);
extern int lnx_text_length(const char *text);
extern int lnx_context_open(int mode);
extern void lnx_context_close(int handle);
extern int lnx_context_is_valid(int handle);
extern int lnx_context_open_count(void);
extern int lnx_loopback_port(int handle);
extern int lnx_can_announce(int handle);
extern int lnx_interface_count(int handle);
extern const char *lnx_interface_address(int handle, int index);
extern const char *lnx_host_name(int handle);
extern int lnx_set_host_name(int handle, const char *name);
extern int lnx_set_ttl(int handle, int seconds);
extern int lnx_ttl(int handle);
extern int lnx_poll(int handle);
extern int lnx_browse_start(int handle, const char *type);
extern int lnx_browse_stop(int handle, const char *type);
extern int lnx_browse_count(int handle);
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
extern int lnx_announce_count(int handle);
extern int lnx_event_count(int handle);
extern int lnx_event_next(int handle);
extern const char *lnx_event_name(int handle);
extern const char *lnx_event_type(int handle);
extern double lnx_events_dropped(int handle);

enum { EV_FOUND = 1, EV_UPDATED = 2, EV_LOST = 3, EV_TYPE = 4, EV_HOST = 5 };

static int s_checks = 0;
static int s_failed = 0;

#define CHECK(cond, ...)                                                      \
    do {                                                                      \
        s_checks++;                                                           \
        if (!(cond)) {                                                        \
            s_failed++;                                                       \
            printf("FAIL line %d: ", __LINE__);                               \
            printf(__VA_ARGS__);                                              \
            printf(" [%s]\n", lnx_last_error());                              \
        }                                                                     \
    } while (0)

#define TYPE "_xtalktest._tcp"

/* Every context the test has open is polled together: a context answers
 * only when it is polled, as a stack's timer would. */
static int s_all[8];
static int s_all_count = 0;

static void pump_once(void)
{
    int i;
    for (i = 0; i < s_all_count; i++)
        (void)lnx_poll(s_all[i]);
}

/* Poll until `handle` has an event of `kind` named `name` (NULL = any), up
 * to `ms`. Events before it are taken and dropped. Returns 1 if it came. */
static int wait_event(int handle, int kind, const char *name, int ms)
{
    int waited = 0;
    for (;;) {
        int got;
        pump_once();
        while ((got = lnx_event_next(handle)) != 0) {
            if (got == kind && (!name || strcmp(lnx_event_name(handle), name) == 0))
                return 1;
        }
        if (waited >= ms)
            return 0;
        sleep_ms(10);
        waited += 10;
    }
}

static void pump_for(int ms)
{
    int waited;
    for (waited = 0; waited < ms; waited += 10) {
        pump_once();
        sleep_ms(10);
    }
}

static void drain(int handle)
{
    while (lnx_event_next(handle) != 0) {
    }
}

static void test_library(void)
{
    CHECK(lnx_abi_version() == 1, "ABI is %d", lnx_abi_version());
    CHECK(strncmp(lnx_library_version(), "lanxt ABI 1; mdns ", 18) == 0, "version text: %s",
          lnx_library_version());
    CHECK(lnx_text_length("abc") == 3 && lnx_text_length("") == 0 && lnx_text_length(NULL) == 0,
          "text_length");
    CHECK(lnx_context_open_count() == 0, "nothing open at the start");
    CHECK(lnx_context_open(7) == 0 && strstr(lnx_last_error(), "mode") != NULL,
          "an unknown mode is refused");
}

/* ---- a packet built by hand: what some other machine might send ---- */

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

/* A response announcing "<label>._xtalktest._tcp.local." on host
 * "ghost.local." at 127.0.0.9 port 9999 with one TXT entry, every record
 * with the given time to live. */
static size_t build_announcement(uint8_t *out, const char *label, uint32_t ttl)
{
    uint8_t rdata[300];
    char instance[200];
    size_t n = 0, r;
    snprintf(instance, sizeof instance, "%s._xtalktest._tcp.local", label);
    memset(out, 0, 12);
    out[2] = 0x84; /* a response, authoritative */
    out[7] = 4;    /* four answers */
    n = 12;
    r = put_name(rdata, instance);
    n += put_record(out + n, "_xtalktest._tcp.local", 12, ttl, rdata, r);
    rdata[0] = 0, rdata[1] = 0, rdata[2] = 0, rdata[3] = 0;
    rdata[4] = (uint8_t)(9999 >> 8), rdata[5] = (uint8_t)(9999 & 0xFF);
    r = 6 + put_name(rdata + 6, "ghost.local");
    n += put_record(out + n, instance, 33, ttl, rdata, r);
    rdata[0] = 5;
    memcpy(rdata + 1, "k=v v", 5);
    n += put_record(out + n, instance, 16, ttl, rdata, 6);
    rdata[0] = 127, rdata[1] = 0, rdata[2] = 0, rdata[3] = 9;
    n += put_record(out + n, "ghost.local", 1, ttl, rdata, 4);
    return n;
}

static test_socket s_raw = TEST_NO_SOCKET;

static void raw_send(int port, const uint8_t *bytes, size_t length)
{
    struct sockaddr_in to;
    if (s_raw == TEST_NO_SOCKET)
        s_raw = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    memset(&to, 0, sizeof to);
    to.sin_family = AF_INET;
    to.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    to.sin_port = htons((unsigned short)port);
    (void)sendto(s_raw, (const char *)bytes, (int)length, 0, (struct sockaddr *)&to, sizeof to);
}

static void test_loopback(void)
{
    int a, b, c, id, id2, index, i, found_version = 0, found_blob = 0;
    static const char blob[4] = {'x', 0, 'y', (char)0xFF};

    a = lnx_context_open(1);
    b = lnx_context_open(1);
    CHECK(a > 0 && b > 0 && a != b, "two loopback contexts open (%d, %d)", a, b);
    s_all[s_all_count++] = a;
    s_all[s_all_count++] = b;
    CHECK(lnx_context_is_valid(a) == 1 && lnx_context_open_count() == 2, "both are valid");
    CHECK(lnx_loopback_port(a) > 0 && lnx_loopback_port(b) > 0 &&
              lnx_loopback_port(a) != lnx_loopback_port(b),
          "each has a port of its own");
    CHECK(lnx_can_announce(a) == 1, "a loopback context can announce");
    CHECK(lnx_interface_count(a) == 1 && strcmp(lnx_interface_address(a, 0), "127.0.0.1") == 0,
          "its one interface is 127.0.0.1");
    CHECK(strcmp(lnx_interface_address(a, 5), "") == 0 && strcmp(lnx_interface_address(a, -1), "") == 0,
          "an interface index out of range is empty");
    CHECK(lnx_text_length(lnx_host_name(a)) > 6 && strstr(lnx_host_name(a), ".local") != NULL,
          "the host name is something.local: %s", lnx_host_name(a));
    CHECK(lnx_set_host_name(a, "alpha-host") == 1 && strcmp(lnx_host_name(a), "alpha-host.local") == 0,
          "the host name can be set: %s", lnx_host_name(a));
    CHECK(lnx_set_host_name(a, "") == 0 && lnx_set_host_name(a, "two.labels") == 0 &&
              lnx_set_host_name(a, "bad name") == 0,
          "an empty, dotted or spaced host name is refused");
    CHECK(lnx_ttl(a) == 120 && lnx_set_ttl(a, 60) == 1 && lnx_ttl(a) == 60, "the time to live is set");
    CHECK(lnx_set_ttl(a, 0) == 0 && lnx_set_ttl(a, 100000) == 0 && lnx_ttl(a) == 60,
          "a time to live out of range is refused");

    /* Browse first, announce second: found by the announcement itself. */
    CHECK(lnx_browse_start(b, TYPE) == 1 && lnx_browse_count(b) == 1, "browse starts");
    CHECK(lnx_browse_start(b, TYPE ".local.") == 1 && lnx_browse_count(b) == 1,
          "the same type spelled in full is the same browse");
    CHECK(lnx_browse_start(b, "http") == 0 && lnx_browse_start(b, "_http") == 0 &&
              lnx_browse_start(b, "_http._xyz") == 0 && lnx_browse_start(b, "") == 0 &&
              lnx_browse_start(b, "_a._b._tcp") == 0,
          "what is not a service type is refused");
    CHECK(lnx_service_count(b) == 0 && lnx_event_count(b) == 0, "nothing is found yet");

    id = lnx_announce_create(a, "Alpha Service", TYPE, 4000);
    CHECK(id > 0, "a service is made");
    CHECK(lnx_announce_count(a) == 0, "and is not announced until started");
    CHECK(lnx_announce_set_txt(a, id, "version", "1.0", 3) == 1, "a TXT entry is set");
    CHECK(lnx_announce_set_txt(a, id, "blob", blob, 4) == 1, "a TXT value may be any bytes");
    CHECK(lnx_announce_set_txt(a, id, "empty", "", 0) == 1, "or empty");
    CHECK(lnx_announce_set_txt(a, id, "bad=key", "x", 1) == 0 &&
              lnx_announce_set_txt(a, id, "", "x", 1) == 0 &&
              lnx_announce_set_txt(a, id, "k", "x", -1) == 0 &&
              lnx_announce_set_txt(a, 999, "k", "x", 1) == 0,
          "a bad key, length or id is refused");
    {
        char big[300];
        memset(big, 'z', sizeof big);
        CHECK(lnx_announce_set_txt(a, id, "k", big, 260) == 0, "an entry over 255 bytes is refused");
    }
    CHECK(lnx_announce_create(a, "Alpha Service", TYPE, 4001) == 0, "the same name twice is refused");
    CHECK(lnx_announce_create(a, "has.dot", TYPE, 4001) == 0 &&
              lnx_announce_create(a, "", TYPE, 4001) == 0 &&
              lnx_announce_create(a, "x", TYPE, 0) == 0 &&
              lnx_announce_create(a, "x", TYPE, 70000) == 0 &&
              lnx_announce_create(a, "x", "nonsense", 80) == 0,
          "a bad name, port or type is refused");
    CHECK(lnx_announce_start(a, id) == 1 && lnx_announce_count(a) == 1, "it is announced");
    CHECK(lnx_announce_start(a, 999) == 0, "an unknown id is not");
    CHECK(lnx_set_host_name(a, "other") == 0, "the host name cannot change under an announcement");

    CHECK(wait_event(b, EV_FOUND, "Alpha Service", 5000) == 1, "the browser finds it");
    CHECK(strcmp(lnx_event_type(b), TYPE) == 0, "the event names its type: %s", lnx_event_type(b));
    CHECK(lnx_service_count(b) == 1, "one service is known");
    index = lnx_service_find(b, "Alpha Service", TYPE) - 1;
    CHECK(index == 0, "and is found by name (%d)", index);
    CHECK(lnx_service_find(b, "alpha service", TYPE) == 1, "whatever the case of its letters");
    CHECK(lnx_service_find(b, "Nobody", TYPE) == 0 && lnx_service_find(b, "", TYPE) == 0 &&
              lnx_service_find(b, "Alpha Service", "junk") == 0,
          "a name that is not there is 0");
    CHECK(lnx_service_matches(b, index, TYPE) == 1 && lnx_service_matches(b, index, "_XTALKTEST._tcp.local.") == 1 &&
              lnx_service_matches(b, index, "_other._tcp") == 0 && lnx_service_matches(b, index, "junk") == 0 &&
              lnx_service_matches(b, 9, TYPE) == 0,
          "it matches its type and no other");
    CHECK(strcmp(lnx_service_name(b, index), "Alpha Service") == 0, "its name: %s",
          lnx_service_name(b, index));
    CHECK(strcmp(lnx_service_type(b, index), TYPE) == 0, "its type: %s", lnx_service_type(b, index));
    CHECK(strcmp(lnx_service_host(b, index), "alpha-host.local") == 0, "its host: %s",
          lnx_service_host(b, index));
    CHECK(lnx_service_port(b, index) == 4000, "its port: %d", lnx_service_port(b, index));
    CHECK(lnx_service_address_count(b, index) == 1 &&
              strcmp(lnx_service_address(b, index, 0), "127.0.0.1") == 0,
          "its address: %s", lnx_service_address(b, index, 0));
    CHECK(lnx_service_txt_count(b, index) == 3, "its TXT entries: %d", lnx_service_txt_count(b, index));
    for (i = 0; i < lnx_service_txt_count(b, index); i++) {
        const char *key = lnx_service_txt_key(b, index, i);
        if (strcmp(key, "version") == 0 && lnx_service_txt_value_length(b, index, i) == 3 &&
            memcmp(lnx_service_txt_value(b, index, i), "1.0", 3) == 0)
            found_version = 1;
        if (strcmp(key, "blob") == 0 && lnx_service_txt_value_length(b, index, i) == 4 &&
            memcmp(lnx_service_txt_value(b, index, i), blob, 4) == 0)
            found_blob = 1;
    }
    CHECK(found_version && found_blob, "the TXT values arrive whole, a NUL inside one included");
    CHECK(strcmp(lnx_service_name(b, 9), "") == 0 && strcmp(lnx_service_type(b, -1), "") == 0 &&
              strcmp(lnx_service_host(b, 9), "") == 0 && lnx_service_port(b, 9) == 0 &&
              lnx_service_address_count(b, 9) == 0 && strcmp(lnx_service_address(b, 0, 9), "") == 0 &&
              lnx_service_txt_count(b, 9) == 0 && strcmp(lnx_service_txt_key(b, 0, 99), "") == 0 &&
              lnx_service_txt_value_length(b, 0, 99) == 0 &&
              lnx_text_length(lnx_service_txt_value(b, 9, 0)) == 0,
          "an index out of range reads as empty");

    /* A change to the TXT record reaches the browser as UPDATED. */
    drain(b);
    CHECK(lnx_announce_set_txt(a, id, "version", "2.0", 3) == 1, "a TXT entry is replaced");
    CHECK(wait_event(b, EV_UPDATED, "Alpha Service", 5000) == 1, "the browser hears the change");
    found_version = 0;
    for (i = 0; i < lnx_service_txt_count(b, 0); i++)
        if (strcmp(lnx_service_txt_key(b, 0, i), "version") == 0 &&
            memcmp(lnx_service_txt_value(b, 0, i), "2.0", 3) == 0)
            found_version = 1;
    CHECK(found_version && lnx_service_txt_count(b, 0) == 3, "and reads the new value");

    /* A late joiner hears no announcement: it finds the service by asking. */
    pump_for(1200); /* let the second announcement go by */
    c = lnx_context_open(1);
    CHECK(c > 0, "a third context opens");
    s_all[s_all_count++] = c;
    CHECK(lnx_browse_types_start(c) == 1 && lnx_browse_count(c) == 0,
          "browsing for types is not counted as a browse");
    CHECK(wait_event(c, EV_TYPE, TYPE, 5000) == 1, "the late joiner learns the type");
    CHECK(lnx_type_count(c) == 1 && strcmp(lnx_type_name(c, 0), TYPE) == 0 &&
              strcmp(lnx_type_name(c, 3), "") == 0,
          "and lists it: %s", lnx_type_name(c, 0));
    CHECK(lnx_browse_start(c, TYPE) == 1, "it browses that type");
    CHECK(wait_event(c, EV_FOUND, "Alpha Service", 5000) == 1, "and finds the service by asking");
    CHECK(lnx_service_port(c, 0) == 4000 && strcmp(lnx_service_address(c, 0, 0), "127.0.0.1") == 0 &&
              lnx_service_txt_count(c, 0) == 3,
          "with its port, address and TXT entries");

    /* A host by name. */
    CHECK(lnx_host_address_count(c, "nobody-here.local") == 0, "an unknown host has no address");
    CHECK(lnx_resolve_start(c, "alpha-host.local") == 1, "a host is asked for");
    CHECK(wait_event(c, EV_HOST, "alpha-host.local", 5000) == 1, "and answered");
    CHECK(lnx_host_address_count(c, "alpha-host") == 1 &&
              strcmp(lnx_host_address(c, "alpha-host.local.", 0), "127.0.0.1") == 0 &&
              strcmp(lnx_host_address(c, "alpha-host", 4), "") == 0,
          "its address is read: %s", lnx_host_address(c, "alpha-host", 0));
    CHECK(lnx_resolve_start(c, "") == 0 && lnx_resolve_start(c, "a..b") == 0,
          "what is not a host name is refused");
    /* A host nothing announces: asked for a few times, then left. */
    CHECK(lnx_resolve_start(b, "ghost-nobody") == 1, "a host that does not exist can be asked for");

    /* Two services of one type, and a second type. */
    id2 = lnx_announce_create(a, "Beta", TYPE, 4002);
    CHECK(id2 > 0 && id2 != id && lnx_announce_start(a, id2) == 1 && lnx_announce_count(a) == 2,
          "a second service is announced");
    CHECK(wait_event(b, EV_FOUND, "Beta", 5000) == 1 && lnx_service_count(b) == 2,
          "and found beside the first");

    /* Goodbye. */
    drain(b);
    drain(c);
    CHECK(lnx_announce_stop(a, id) == 1 && lnx_announce_count(a) == 1, "the first is withdrawn");
    CHECK(lnx_announce_stop(a, id) == 0, "once");
    CHECK(wait_event(b, EV_LOST, "Alpha Service", 5000) == 1, "the browser hears it go");
    CHECK(wait_event(c, EV_LOST, "Alpha Service", 5000) == 1, "and so does the late joiner");
    CHECK(lnx_service_count(b) == 1 && strcmp(lnx_service_name(b, 0), "Beta") == 0, "Beta stays");

    /* Stop browsing: what was found is forgotten without events. */
    drain(c);
    CHECK(lnx_browse_stop(c, TYPE) == 1 && lnx_browse_count(c) == 0 && lnx_service_count(c) == 0 &&
              lnx_event_count(c) == 0,
          "a stopped browse forgets its services quietly");
    CHECK(lnx_browse_stop(c, TYPE) == 0, "and stops once");
    CHECK(lnx_browse_types_stop(c) == 1 && lnx_type_count(c) == 0 && lnx_browse_types_stop(c) == 0,
          "the type browse stops too");

    /* A third party's packet, built by hand: found, then LOST when its one
     * second runs out with no goodbye. */
    {
        uint8_t packet[1200];
        size_t length = build_announcement(packet, "Ghost", 1);
        drain(b);
        raw_send(lnx_loopback_port(b), packet, length);
        CHECK(wait_event(b, EV_FOUND, "Ghost", 3000) == 1, "a hand-built announcement is found");
        index = lnx_service_find(b, "Ghost", TYPE) - 1;
        CHECK(index >= 0 && lnx_service_port(b, index) == 9999 &&
                  strcmp(lnx_service_host(b, index), "ghost.local") == 0 &&
                  strcmp(lnx_service_address(b, index, 0), "127.0.0.9") == 0 &&
                  lnx_service_txt_count(b, index) == 1 &&
                  strcmp(lnx_service_txt_key(b, index, 0), "k") == 0 &&
                  lnx_service_txt_value_length(b, index, 0) == 3,
              "with what the packet said");
        CHECK(wait_event(b, EV_LOST, "Ghost", 4000) == 1, "and lost when its time runs out");
        CHECK(lnx_service_find(b, "Ghost", TYPE) == 0, "it is gone from the list");

        /* Damaged copies of it: every length, and bytes flipped. None may
         * hurt; under ASan this is the proof. */
        length = build_announcement(packet, "Hurt", 120);
        for (i = 0; i < (int)length; i += 3) {
            raw_send(lnx_loopback_port(b), packet, (size_t)i);
            if (i % 30 == 0)
                pump_once();
        }
        for (i = 12; i < (int)length; i++) {
            uint8_t saved = packet[i];
            packet[i] = (uint8_t)(saved ^ 0xFF);
            raw_send(lnx_loopback_port(b), packet, length);
            packet[i] = (uint8_t)(saved ^ 0xC0);
            raw_send(lnx_loopback_port(b), packet, length);
            packet[i] = saved;
            if (i % 10 == 0)
                pump_once();
        }
        pump_for(100);
        CHECK(lnx_context_is_valid(b) == 1, "damaged packets are survived");
        drain(b);
    }

    CHECK(lnx_events_dropped(b) == 0.0, "no event was dropped");
    CHECK(lnx_event_next(b) == 0 && strcmp(lnx_event_name(b), "") == 0 &&
              strcmp(lnx_event_type(b), "") == 0,
          "an empty queue gives no event");

    /* Closing a context says goodbye for what it still announces. */
    drain(b);
    lnx_context_close(a);
    s_all[0] = b;
    s_all[1] = c;
    s_all_count = 2;
    CHECK(wait_event(b, EV_LOST, "Beta", 5000) == 1, "closing the announcer withdraws its services");
    CHECK(lnx_context_is_valid(a) == 0 && lnx_context_open_count() == 2, "the closed handle is stale");

    /* A stale handle is harmless everywhere. */
    CHECK(lnx_poll(a) == 0 && lnx_browse_start(a, TYPE) == 0 && lnx_browse_stop(a, TYPE) == 0 &&
              lnx_browse_count(a) == 0 && lnx_browse_types_start(a) == 0 &&
              lnx_browse_types_stop(a) == 0 && lnx_type_count(a) == 0 &&
              strcmp(lnx_type_name(a, 0), "") == 0 && lnx_service_count(a) == 0 &&
              lnx_service_find(a, "x", TYPE) == 0 && lnx_service_matches(a, 0, TYPE) == 0 && strcmp(lnx_service_name(a, 0), "") == 0 &&
              strcmp(lnx_service_type(a, 0), "") == 0 && strcmp(lnx_service_host(a, 0), "") == 0 &&
              lnx_service_port(a, 0) == 0 && lnx_service_address_count(a, 0) == 0 &&
              strcmp(lnx_service_address(a, 0, 0), "") == 0 && lnx_service_txt_count(a, 0) == 0 &&
              strcmp(lnx_service_txt_key(a, 0, 0), "") == 0 &&
              lnx_service_txt_value_length(a, 0, 0) == 0 && lnx_resolve_start(a, "x") == 0 &&
              lnx_host_address_count(a, "x") == 0 && strcmp(lnx_host_address(a, "x", 0), "") == 0 &&
              lnx_announce_create(a, "x", TYPE, 80) == 0 &&
              lnx_announce_set_txt(a, 1, "k", "v", 1) == 0 && lnx_announce_start(a, 1) == 0 &&
              lnx_announce_stop(a, 1) == 0 && lnx_announce_count(a) == 0 &&
              lnx_event_count(a) == 0 && lnx_event_next(a) == 0 &&
              strcmp(lnx_event_name(a), "") == 0 && strcmp(lnx_event_type(a), "") == 0 &&
              lnx_events_dropped(a) == 0.0 && lnx_loopback_port(a) == 0 &&
              lnx_can_announce(a) == 0 && lnx_interface_count(a) == 0 &&
              strcmp(lnx_interface_address(a, 0), "") == 0 && strcmp(lnx_host_name(a), "") == 0 &&
              lnx_set_host_name(a, "x") == 0 && lnx_set_ttl(a, 10) == 0 && lnx_ttl(a) == 0,
          "every call on a stale handle is a no-op");
    lnx_context_close(a);
    lnx_context_close(0);
    lnx_context_close(-5);

    lnx_context_close(b);
    lnx_context_close(c);
    s_all_count = 0;
    CHECK(lnx_context_open_count() == 0, "everything is closed");

    /* The handle table fills and says so. */
    {
        int handles[40], count = 0, refused;
        while (count < 40 && (handles[count] = lnx_context_open(1)) > 0)
            count++;
        refused = (count < 40);
        CHECK(refused && count == 16 && strstr(lnx_last_error(), "too many") != NULL,
              "the seventeenth context is refused (%d opened)", count);
        while (count > 0)
            lnx_context_close(handles[--count]);
        CHECK(lnx_context_open_count() == 0, "and all sixteen close");
    }
}

static void test_network(void)
{
    const char *require = getenv("LANXT_REQUIRE_NETWORK");
    int required = require && require[0] == '1';
    int a, b, id, found;
    a = lnx_context_open(0);
    if (a <= 0) {
        printf("NOTE network: no network context here (%s)\n", lnx_last_error());
        if (required)
            CHECK(0, "LANXT_REQUIRE_NETWORK is set and no network context opened");
        return;
    }
    b = lnx_context_open(0);
    CHECK(b > 0, "a second network context shares the mDNS port");
    CHECK(lnx_loopback_port(a) == 0, "a network context has no loopback port");
    /* One getter a statement: each returns the context's one text buffer. */
    printf("NOTE network: %d interface(s), first %s", lnx_interface_count(a),
           lnx_interface_address(a, 0));
    printf(", host %s, can announce %d\n", lnx_host_name(a), lnx_can_announce(a));
    if (b <= 0 || !lnx_can_announce(a)) {
        lnx_context_close(a);
        lnx_context_close(b);
        if (required)
            CHECK(0, "LANXT_REQUIRE_NETWORK is set and this machine cannot announce");
        return;
    }
    s_all[0] = a;
    s_all[1] = b;
    s_all_count = 2;
    (void)lnx_browse_start(b, TYPE);
    id = lnx_announce_create(a, "Network Smoke", TYPE, 4100);
    CHECK(id > 0 && lnx_announce_start(a, id) == 1, "a service is announced on the network");
    found = wait_event(b, EV_FOUND, "Network Smoke", 4000);
    printf("NOTE network: real multicast %s\n",
           found ? "carried the announcement to a second socket" : "did not arrive (no multicast here)");
    if (found) {
        CHECK(lnx_service_port(b, lnx_service_find(b, "Network Smoke", TYPE) - 1) == 4100,
              "the service found over multicast has its port");
        CHECK(lnx_announce_stop(a, id) == 1 && wait_event(b, EV_LOST, "Network Smoke", 4000) == 1,
              "and its goodbye arrives");
    } else if (required) {
        CHECK(0, "LANXT_REQUIRE_NETWORK is set and multicast did not arrive");
    }
    lnx_context_close(a);
    lnx_context_close(b);
    s_all_count = 0;
    CHECK(lnx_context_open_count() == 0, "the network contexts close");
}

int main(void)
{
    test_library();
    test_loopback();
    test_network();
    if (s_raw != TEST_NO_SOCKET)
        test_close(s_raw);
    printf("lanxt smoke: %d checks, %d failed (%s)\n", s_checks, s_failed, lnx_library_version());
    return s_failed == 0 ? 0 : 1;
}
