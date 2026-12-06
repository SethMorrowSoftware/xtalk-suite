/*
 * lan_shim.c
 * ----------------------------------------------------------------------------
 * The C shim of lanxt: mDNS and DNS-SD (the "Bonjour" or "zeroconf" way
 * programs find each other on a local network, RFC 6762 and RFC 6763) behind
 * a flat C ABI that the xTalk Builder (LCB) foreign function interface can
 * call. A stack announces a service ("I am a chat peer on port 4000") and
 * finds the services other machines announce (printers, other copies of
 * itself, anything), with no server and no address typed by anyone.
 *
 * The packet work (names, records, compression) is mjansson/mdns, one public
 * domain header (src/third_party/mdns/mdns.h). What this file adds is what
 * that header leaves to its caller: the sockets and interfaces, a table of
 * what has been heard and when it expires, the answers to other machines'
 * questions, and a queue of events for the stack to read. Its conventions
 * are the suite's:
 *
 *   - A CONTEXT IS A HANDLE: a positive int, generation-tagged, 0 = invalid.
 *     A stale or never-opened handle is a harmless no-op: getters return 0
 *     or empty, actions return 0.
 *   - POLL OR NOTHING. There is no thread here. Sockets are read, questions
 *     answered, queries repeated and old records expired inside lnx_poll,
 *     when the stack calls it (from a script timer, a few times a second).
 *     Nothing can reach script from another thread because there is no
 *     other thread (suite rule 1).
 *   - TEXT IS UTF-8. Text out is a pointer to a buffer this file owns (read
 *     as a Pointer by the binding, never as ZStringNative: the engine FREES
 *     a returned C string), valid until the next call on this library.
 *   - NOTHING THROWS: this is C. A refusal returns 0 and lnx_last_error()
 *     says why.
 *
 * Safety. Every packet on the network is somebody else's bytes. mdns.h
 * bounds-checks what it parses; this file caps what it keeps (services,
 * hosts, types, events, TXT entries; the LNX_MAX_ numbers below), copies
 * every name out of the packet before the packet is gone, and reads at most
 * LNX_MAX_DATAGRAMS datagrams a poll, so a flood is a slow poll and not a
 * frozen engine.
 *
 * Two kinds of context.
 *   - A NETWORK context (mode 0) binds UDP port 5353 (shared with the
 *     system's own mDNS service, as every mDNS program does) and joins the
 *     group 224.0.0.251 on every interface that is up. IPv4 carries the
 *     packets; IPv6 addresses of what is found are still reported.
 *   - A LOOPBACK context (mode 1) never touches the network: it binds a UDP
 *     port on 127.0.0.1, and what it "multicasts" goes to every other
 *     loopback context in this process and to itself. The packets, the
 *     parsing and the tables are the same code. It is how the tests run on a
 *     machine with no network, and how a stack can be tried offline.
 *
 * Build: compiled into ONE shared library named "lanxt" (lanxt.so /
 * lanxt.dll / lanxt.dylib). See CMakeLists.txt.
 * ----------------------------------------------------------------------------
 */

#if defined(_WIN32)
    #define WIN32_LEAN_AND_MEAN
    #define _WINSOCK_DEPRECATED_NO_WARNINGS
    #include <winsock2.h>
    #include <ws2tcpip.h>
    #include <iphlpapi.h>
    #include <windows.h>
    #define LNX_API __declspec(dllexport)
    typedef int lnx_socklen;
#else
    #include <arpa/inet.h>
    #include <fcntl.h>
    #include <ifaddrs.h>
    #include <net/if.h>
    #include <netdb.h>
    #include <netinet/in.h>
    #include <sys/select.h>
    #include <sys/socket.h>
    #include <sys/types.h>
    #include <time.h>
    #include <unistd.h>
    #define LNX_API __attribute__((visibility("default")))
    typedef socklen_t lnx_socklen;
#endif

#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* mdns.h sends with sendto() from inside its own functions. A loopback
 * context needs "to the multicast group" to mean "to every loopback context
 * here", so the header is compiled with its sendto routed through
 * lnx_sendto_hook (defined below, after the #undef). The system headers are
 * already included above, so the macro renames nothing of theirs. */
#if defined(_WIN32)
static int lnx_sendto_hook(SOCKET sock, const char *bytes, int length, int flags,
                           const struct sockaddr *to, int to_length);
#else
static ssize_t lnx_sendto_hook(int sock, const void *bytes, size_t length, int flags,
                               const struct sockaddr *to, socklen_t to_length);
#endif
#define sendto lnx_sendto_hook
#if defined(_MSC_VER)
    #pragma warning(push)
    #pragma warning(disable : 4244 4267 4018 4100 4146)
#elif defined(__GNUC__)
    #pragma GCC diagnostic push
    #pragma GCC diagnostic ignored "-Wsign-compare"
    #pragma GCC diagnostic ignored "-Wunused-parameter"
    #pragma GCC diagnostic ignored "-Wunused-function"
    #pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#endif
#include "mdns.h"
#if defined(_MSC_VER)
    #pragma warning(pop)
#elif defined(__GNUC__)
    #pragma GCC diagnostic pop
#endif
#undef sendto

/* Bump when the exported ABI changes; src/lanxt.lcb's checkABI() names the
 * same number and refuses a library that answers another. */
#define LNX_ABI_VERSION 1

/* The version of mjansson/mdns vendored in src/third_party/mdns. */
#define LNX_MDNS_VERSION "1.4.3"

/* Contexts open at one time. */
#define LNX_MAX_HANDLES 16

/* What a context keeps, at most. */
#define LNX_MAX_SERVICES 4096
#define LNX_MAX_HOSTS 1024
#define LNX_MAX_TYPES 1024
#define LNX_MAX_BROWSES 64
#define LNX_MAX_ANNOUNCES 64
#define LNX_MAX_EVENTS 10000
#define LNX_MAX_INTERFACES 16
#define LNX_MAX_ADDRESSES 8
#define LNX_MAX_TXT 64
#define LNX_MAX_TXT_BYTES 1000

/* Datagrams read in one poll. */
#define LNX_MAX_DATAGRAMS 128

/* A whole DNS name, and one label of it. */
#define LNX_MAX_NAME 255
#define LNX_MAX_LABEL 63

/* How long (seconds) other machines may remember what this one announces,
 * unless the stack sets another: RFC 6762's value for records that name a
 * host. */
#define LNX_DEFAULT_TTL 120
#define LNX_MAX_TTL 4500

/* Event kinds, as lnx_event_next returns them. The binding has the same
 * list as words. */
enum {
    LNX_EVENT_NONE = 0,
    LNX_EVENT_FOUND = 1,   /* a service of a browsed type is known, with its host and port */
    LNX_EVENT_UPDATED = 2, /* a found service changed (port, host, addresses or TXT) */
    LNX_EVENT_LOST = 3,    /* a found service said goodbye or was not heard from in time */
    LNX_EVENT_TYPE = 4,    /* a service type new to this context was seen */
    LNX_EVENT_HOST = 5     /* a host asked for with lnx_resolve_start has an address */
};

#define LNX_MDNS_GROUP 0xE00000FBu /* 224.0.0.251 */
static const char LNX_META[] = "_services._dns-sd._udp.local.";

/* ---------------------------------------------------------------- types */

typedef struct {
    char *key;
    char *value;
    int value_length;
} lnx_txt;

typedef struct {
    char *instance; /* "My Printer._ipp._tcp.local." */
    char *type;     /* "_ipp._tcp.local." */
    char *host;     /* "printer.local.", or NULL until an SRV record is heard */
    int port;
    lnx_txt txt[LNX_MAX_TXT];
    int txt_count;
    double expires;      /* when the PTR record's time runs out */
    double first_seen;
    double next_resolve; /* when to ask again for what is missing */
    int resolve_tries;
    int reported;        /* a FOUND event has been queued */
    int changed;         /* something a stack can read changed since the last event */
} lnx_service;

typedef struct {
    char *name; /* "printer.local." */
    char addresses[LNX_MAX_ADDRESSES][48];
    double expires[LNX_MAX_ADDRESSES];
    int count;
    int wanted;   /* asked for by lnx_resolve_start */
    int reported; /* a HOST event has been queued */
    double next_query;
    int tries;
} lnx_host;

typedef struct {
    char *type; /* "_ipp._tcp.local.", or LNX_META */
    double next_query;
    double interval;
} lnx_browse;

typedef struct {
    int id;
    char *label;    /* "My Chat" */
    char *type;     /* "_chat._tcp.local." */
    char *instance; /* "My Chat._chat._tcp.local." */
    int port;
    lnx_txt txt[LNX_MAX_TXT];
    int txt_count;
    int txt_bytes;
    int started;
    int announces_left;
    double next_announce;
} lnx_announce;

typedef struct {
    int kind;
    char *name;
    char *type;
} lnx_event;

typedef struct {
    int in_use;
    int generation;
    int mode;   /* 0 network, 1 loopback */
    int legacy; /* a network context that could not bind 5353: it can browse, not announce */
#if defined(_WIN32)
    SOCKET sock;
#else
    int sock;
#endif
    int port; /* the port the socket is bound to */

    uint32_t interfaces[LNX_MAX_INTERFACES]; /* IPv4 addresses, network order */
    int interface_count;
    double next_interface_scan;

    char *host_name; /* "mymachine.local." */
    int ttl;

    lnx_service *services;
    int service_count, service_capacity;
    lnx_host *hosts;
    int host_count, host_capacity;
    char **types;
    int type_count, type_capacity;
    lnx_browse browses[LNX_MAX_BROWSES];
    int browse_count;
    lnx_announce announces[LNX_MAX_ANNOUNCES];
    int announce_count;
    int next_announce_id;

    lnx_event *events;
    int event_head, event_count, event_capacity;
    double events_dropped;
    lnx_event current; /* the event lnx_event_next last handed out */

    char *scratch; /* the text a getter last returned */
} lnx_context;

static lnx_context g_contexts[LNX_MAX_HANDLES];
static char g_error[512];
static char g_version[96];
static int g_sockets_started;

/* The receive and send buffers, aligned for mdns.h's header casts. */
static uint32_t g_receive[9000 / 4 + 1];
static uint32_t g_send[4096 / 4];

/* ------------------------------------------------------------ small things */

static void set_error(const char *format, ...)
{
    va_list arguments;
    va_start(arguments, format);
    vsnprintf(g_error, sizeof g_error, format, arguments);
    va_end(arguments);
}

static void clear_error(void)
{
    g_error[0] = 0;
}

static double now_ms(void)
{
#if defined(_WIN32)
    return (double)GetTickCount64();
#else
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec * 1000.0 + (double)t.tv_nsec / 1000000.0;
#endif
}

static char *copy_text(const char *text, size_t length)
{
    char *copy = (char *)malloc(length + 1);
    if (!copy)
        return NULL;
    if (length)
        memcpy(copy, text, length);
    copy[length] = 0;
    return copy;
}

static char lower_of(char c)
{
    return (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c;
}

/* DNS names compare without regard to ASCII case. */
static int same_name(const char *a, const char *b)
{
    if (!a || !b)
        return 0;
    while (*a && *b) {
        if (lower_of(*a) != lower_of(*b))
            return 0;
        a++;
        b++;
    }
    return *a == *b;
}

static int same_name_n(const char *a, size_t a_length, const char *b)
{
    size_t i;
    if (!a || !b || strlen(b) != a_length)
        return 0;
    for (i = 0; i < a_length; i++)
        if (lower_of(a[i]) != lower_of(b[i]))
            return 0;
    return 1;
}

static int ends_with_name(const char *text, const char *suffix)
{
    size_t text_length = strlen(text), suffix_length = strlen(suffix);
    if (suffix_length > text_length)
        return 0;
    return same_name(text + (text_length - suffix_length), suffix);
}

static int handle_of(int slot, int generation)
{
    return (generation << 8) | (slot + 1);
}

static lnx_context *context_of(int handle)
{
    int slot = (handle & 0xFF) - 1;
    int generation = handle >> 8;
    if (handle <= 0 || slot < 0 || slot >= LNX_MAX_HANDLES)
        return NULL;
    if (!g_contexts[slot].in_use || g_contexts[slot].generation != generation)
        return NULL;
    return &g_contexts[slot];
}

static lnx_context *context_or_error(int handle)
{
    lnx_context *c = context_of(handle);
    if (!c)
        set_error("not an open lanxt context: %d", handle);
    return c;
}

/* The text a getter returns: owned by the context, replaced by the next. */
static const char *scratch_set(lnx_context *c, const char *text)
{
    free(c->scratch);
    c->scratch = copy_text(text ? text : "", text ? strlen(text) : 0);
    return c->scratch ? c->scratch : "";
}

/* ----------------------------------------------------------------- names */

/* A service type as a stack writes it ("_http._tcp", "_http._tcp.local" or
 * "_http._tcp.local.") to the full name the wire uses ("_http._tcp.local.").
 * Refuses anything that is not two labels beginning with an underscore, the
 * second of them _tcp or _udp. */
static int type_normalize(const char *text, char *out, size_t capacity)
{
    char work[LNX_MAX_NAME + 1];
    size_t length, first;
    const char *dot;
    if (!text) {
        set_error("a service type is needed, such as _http._tcp");
        return 0;
    }
    length = strlen(text);
    if (length == 0 || length > 200) {
        set_error("a service type is needed, such as _http._tcp");
        return 0;
    }
    memcpy(work, text, length + 1);
    if (work[length - 1] == '.')
        work[--length] = 0;
    if (length > 6 && same_name(work + length - 6, ".local"))
        work[length -= 6] = 0;
    dot = strchr(work, '.');
    if (work[0] != '_' || !dot || dot[1] != '_' || strchr(dot + 1, '.')) {
        set_error("not a service type: \"%s\" (it is written like _http._tcp)", text);
        return 0;
    }
    first = (size_t)(dot - work);
    if (first < 2 || first > LNX_MAX_LABEL ||
        !(same_name(dot + 1, "_tcp") || same_name(dot + 1, "_udp"))) {
        set_error("not a service type: \"%s\" (it ends in ._tcp or ._udp)", text);
        return 0;
    }
    snprintf(out, capacity, "%s.local.", work);
    return 1;
}

/* "_http._tcp.local." as a stack reads it: "_http._tcp". */
static void type_for_script(const char *type, char *out, size_t capacity)
{
    size_t length = strlen(type);
    if (length >= 7 && same_name(type + length - 7, ".local."))
        length -= 7;
    if (length >= capacity)
        length = capacity - 1;
    memcpy(out, type, length);
    out[length] = 0;
}

/* The instance's own label: "My Printer._ipp._tcp.local." less its type. */
static void label_of(const char *instance, const char *type, char *out, size_t capacity)
{
    size_t length = strlen(instance), type_length = strlen(type);
    if (length > type_length + 1 && ends_with_name(instance, type))
        length -= type_length + 1;
    if (length >= capacity)
        length = capacity - 1;
    memcpy(out, instance, length);
    out[length] = 0;
}

/* A host name as a stack writes it ("printer", "printer.local") to the wire's
 * "printer.local.". */
static int host_normalize(const char *text, char *out, size_t capacity)
{
    char work[LNX_MAX_NAME + 1];
    size_t length, i, label = 0;
    if (!text || !(length = strlen(text)) || length > 200) {
        set_error("a host name is needed, such as printer.local");
        return 0;
    }
    memcpy(work, text, length + 1);
    if (work[length - 1] == '.')
        work[--length] = 0;
    if (length > 6 && same_name(work + length - 6, ".local"))
        work[length -= 6] = 0;
    if (length == 0) {
        set_error("a host name is needed, such as printer.local");
        return 0;
    }
    for (i = 0; i <= length; i++) {
        unsigned char ch = (unsigned char)work[i];
        if (ch == '.' || ch == 0) {
            if (label == 0 || label > LNX_MAX_LABEL) {
                set_error("not a host name: \"%s\"", text);
                return 0;
            }
            label = 0;
        } else if (ch <= ' ' || ch == 127) {
            set_error("not a host name: \"%s\"", text);
            return 0;
        } else {
            label++;
        }
    }
    snprintf(out, capacity, "%s.local.", work);
    return 1;
}

/* ---------------------------------------------------------------- sockets */

#if defined(_WIN32)
    #define LNX_NO_SOCKET INVALID_SOCKET
    #define lnx_close_socket closesocket
#else
    #define LNX_NO_SOCKET (-1)
    #define lnx_close_socket close
#endif

static int sockets_start(void)
{
#if defined(_WIN32)
    if (!g_sockets_started) {
        WSADATA data;
        if (WSAStartup(MAKEWORD(2, 2), &data) != 0) {
            set_error("Windows sockets would not start");
            return 0;
        }
        g_sockets_started = 1;
    }
#else
    g_sockets_started = 1;
#endif
    return 1;
}

/* The hook mdns.h's sends go through (see the #define above). A send to the
 * mDNS group from a loopback context's socket goes to every loopback
 * context's port on 127.0.0.1 instead; everything else is the real sendto. */
#if defined(_WIN32)
static int lnx_sendto_hook(SOCKET sock, const char *bytes, int length, int flags,
                           const struct sockaddr *to, int to_length)
#else
static ssize_t lnx_sendto_hook(int sock, const void *bytes, size_t length, int flags,
                               const struct sockaddr *to, socklen_t to_length)
#endif
{
    int i, loopback = 0;
    for (i = 0; i < LNX_MAX_HANDLES; i++)
        if (g_contexts[i].in_use && g_contexts[i].mode == 1 && g_contexts[i].sock == sock)
            loopback = 1;
    if (loopback && to && to->sa_family == AF_INET) {
        struct sockaddr_in destination;
        memcpy(&destination, to, sizeof destination);
        if (ntohl(destination.sin_addr.s_addr) == LNX_MDNS_GROUP) {
            for (i = 0; i < LNX_MAX_HANDLES; i++) {
                struct sockaddr_in peer;
                if (!g_contexts[i].in_use || g_contexts[i].mode != 1 || !g_contexts[i].port)
                    continue;
                memset(&peer, 0, sizeof peer);
                peer.sin_family = AF_INET;
                peer.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
                peer.sin_port = htons((unsigned short)g_contexts[i].port);
                (void)sendto(sock, bytes, length, flags, (const struct sockaddr *)&peer,
                             (lnx_socklen)sizeof peer);
            }
#if defined(_WIN32)
            return length;
#else
            return (ssize_t)length;
#endif
        }
    }
    return sendto(sock, bytes, length, flags, to, to_length);
}

/* The IPv4 addresses of the interfaces that are up and can multicast, the
 * loopback one left out. */
static int interfaces_read(uint32_t *out, int capacity)
{
    int count = 0;
#if defined(_WIN32)
    ULONG size = 16000;
    IP_ADAPTER_ADDRESSES *adapters = NULL, *adapter;
    ULONG result = ERROR_BUFFER_OVERFLOW;
    int tries;
    for (tries = 0; tries < 4 && result == ERROR_BUFFER_OVERFLOW; tries++) {
        free(adapters);
        adapters = (IP_ADAPTER_ADDRESSES *)malloc(size);
        if (!adapters)
            return 0;
        result = GetAdaptersAddresses(AF_INET, GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_ANYCAST |
                                                   GAA_FLAG_SKIP_DNS_SERVER,
                                      NULL, adapters, &size);
    }
    if (result != NO_ERROR) {
        free(adapters);
        return 0;
    }
    for (adapter = adapters; adapter; adapter = adapter->Next) {
        IP_ADAPTER_UNICAST_ADDRESS *unicast;
        if (adapter->OperStatus != IfOperStatusUp || adapter->IfType == IF_TYPE_SOFTWARE_LOOPBACK)
            continue;
        if (adapter->TunnelType == TUNNEL_TYPE_TEREDO)
            continue;
        for (unicast = adapter->FirstUnicastAddress; unicast; unicast = unicast->Next) {
            struct sockaddr_in *address;
            if (!unicast->Address.lpSockaddr || unicast->Address.lpSockaddr->sa_family != AF_INET)
                continue;
            address = (struct sockaddr_in *)unicast->Address.lpSockaddr;
            if ((ntohl(address->sin_addr.s_addr) >> 24) == 127)
                continue;
            if (count < capacity)
                out[count++] = address->sin_addr.s_addr;
        }
    }
    free(adapters);
#else
    struct ifaddrs *list = NULL, *item;
    if (getifaddrs(&list) != 0)
        return 0;
    for (item = list; item; item = item->ifa_next) {
        struct sockaddr_in address;
        if (!item->ifa_addr || item->ifa_addr->sa_family != AF_INET)
            continue;
        if (!(item->ifa_flags & IFF_UP) || !(item->ifa_flags & IFF_MULTICAST))
            continue;
        if (item->ifa_flags & (IFF_LOOPBACK | IFF_POINTOPOINT))
            continue;
        memcpy(&address, item->ifa_addr, sizeof address);
        if (count < capacity)
            out[count++] = address.sin_addr.s_addr;
    }
    freeifaddrs(list);
#endif
    return count;
}

/* Join the group on every interface (a second join of one is refused by the
 * system and ignored here), and remember the addresses. */
static void interfaces_scan(lnx_context *c)
{
    uint32_t found[LNX_MAX_INTERFACES];
    int count, i;
    c->next_interface_scan = now_ms() + 10000.0;
    if (c->mode == 1) {
        c->interfaces[0] = htonl(INADDR_LOOPBACK);
        c->interface_count = 1;
        return;
    }
    count = interfaces_read(found, LNX_MAX_INTERFACES);
    for (i = 0; i < count; i++) {
        struct ip_mreq request;
        memset(&request, 0, sizeof request);
        request.imr_multiaddr.s_addr = htonl(LNX_MDNS_GROUP);
        request.imr_interface.s_addr = found[i];
        (void)setsockopt(c->sock, IPPROTO_IP, IP_ADD_MEMBERSHIP, (const char *)&request,
                         sizeof request);
    }
    memcpy(c->interfaces, found, sizeof(uint32_t) * (size_t)count);
    c->interface_count = count;
}

/* Run `send` once per interface, the socket's outgoing interface set to each
 * in turn: a multicast packet leaves by one interface only. `address` is
 * the interface's own address, for the A record a packet may carry. */
typedef void (*lnx_send_fn)(lnx_context *c, uint32_t address, void *user);

static void each_interface(lnx_context *c, lnx_send_fn send, void *user)
{
    int i;
    if (c->mode == 1 || c->interface_count == 0) {
        send(c, c->mode == 1 ? htonl(INADDR_LOOPBACK) : 0, user);
        return;
    }
    for (i = 0; i < c->interface_count; i++) {
        struct in_addr address;
        address.s_addr = c->interfaces[i];
        (void)setsockopt(c->sock, IPPROTO_IP, IP_MULTICAST_IF, (const char *)&address,
                         sizeof address);
        send(c, c->interfaces[i], user);
    }
}

/* The local address the system would use to reach `to`: the right A record
 * for an answer sent to that one machine. */
static uint32_t local_address_toward(lnx_context *c, const struct sockaddr *to, size_t to_length)
{
    uint32_t result = c->interface_count ? c->interfaces[0] : 0;
    struct sockaddr_in local;
    lnx_socklen local_length = (lnx_socklen)sizeof local;
#if defined(_WIN32)
    SOCKET probe;
#else
    int probe;
#endif
    if (c->mode == 1)
        return htonl(INADDR_LOOPBACK);
    if (!to || to->sa_family != AF_INET)
        return result;
    probe = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (probe == LNX_NO_SOCKET)
        return result;
    if (connect(probe, to, (lnx_socklen)to_length) == 0 &&
        getsockname(probe, (struct sockaddr *)&local, &local_length) == 0 &&
        local.sin_addr.s_addr != 0)
        result = local.sin_addr.s_addr;
    lnx_close_socket(probe);
    return result;
}

static void socket_nonblocking(lnx_context *c)
{
#if defined(_WIN32)
    unsigned long on = 1;
    ioctlsocket(c->sock, FIONBIO, &on);
#else
    int flags = fcntl(c->sock, F_GETFL, 0);
    fcntl(c->sock, F_SETFL, flags | O_NONBLOCK);
#endif
}

static int socket_open(lnx_context *c)
{
    struct sockaddr_in address;
    lnx_socklen length = (lnx_socklen)sizeof address;
    memset(&address, 0, sizeof address);
    address.sin_family = AF_INET;
#if defined(__APPLE__)
    address.sin_len = sizeof address;
#endif
    c->legacy = 0;
    if (c->mode == 1) {
        c->sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (c->sock == LNX_NO_SOCKET) {
            set_error("no UDP socket could be made");
            return 0;
        }
        address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        if (bind(c->sock, (struct sockaddr *)&address, sizeof address) != 0) {
            lnx_close_socket(c->sock);
            c->sock = LNX_NO_SOCKET;
            set_error("no UDP port on 127.0.0.1 could be bound");
            return 0;
        }
        socket_nonblocking(c);
    } else {
        int sock;
        address.sin_addr.s_addr = htonl(INADDR_ANY);
        address.sin_port = htons(MDNS_PORT);
        sock = mdns_socket_open_ipv4(&address);
        if (sock < 0) {
            /* Port 5353 is held by a program that does not share it. An
             * ordinary port can still ask and be answered. */
            address.sin_port = 0;
            sock = mdns_socket_open_ipv4(&address);
            c->legacy = 1;
        }
        if (sock < 0) {
            c->sock = LNX_NO_SOCKET;
            set_error("the mDNS socket could not be opened (is there a network?)");
            return 0;
        }
#if defined(_WIN32)
        c->sock = (SOCKET)sock;
#else
        c->sock = sock;
#endif
    }
    memset(&address, 0, sizeof address);
    if (getsockname(c->sock, (struct sockaddr *)&address, &length) == 0)
        c->port = ntohs(address.sin_port);
    return 1;
}

static int socket_readable(lnx_context *c)
{
    fd_set set;
    struct timeval none;
    none.tv_sec = 0;
    none.tv_usec = 0;
    FD_ZERO(&set);
    FD_SET(c->sock, &set);
#if defined(_WIN32)
    return select(0, &set, NULL, NULL, &none) > 0;
#else
    if (c->sock >= FD_SETSIZE)
        return 1; /* recvfrom is non-blocking: asking it is safe */
    return select(c->sock + 1, &set, NULL, NULL, &none) > 0;
#endif
}

/* ----------------------------------------------------------------- events */

static void event_clear(lnx_event *event)
{
    free(event->name);
    free(event->type);
    event->name = NULL;
    event->type = NULL;
    event->kind = LNX_EVENT_NONE;
}

static void event_push(lnx_context *c, int kind, const char *name, const char *type)
{
    lnx_event *event;
    if (c->event_count >= LNX_MAX_EVENTS) {
        c->events_dropped += 1.0;
        return;
    }
    if (c->event_count == c->event_capacity) {
        int capacity = c->event_capacity ? c->event_capacity * 2 : 32, i;
        lnx_event *grown = (lnx_event *)malloc(sizeof(lnx_event) * (size_t)capacity);
        if (!grown) {
            c->events_dropped += 1.0;
            return;
        }
        for (i = 0; i < c->event_count; i++)
            grown[i] = c->events[(c->event_head + i) % c->event_capacity];
        free(c->events);
        c->events = grown;
        c->event_head = 0;
        c->event_capacity = capacity;
    }
    event = &c->events[(c->event_head + c->event_count) % c->event_capacity];
    event->kind = kind;
    event->name = copy_text(name ? name : "", name ? strlen(name) : 0);
    event->type = copy_text(type ? type : "", type ? strlen(type) : 0);
    if (!event->name || !event->type) {
        event_clear(event);
        c->events_dropped += 1.0;
        return;
    }
    c->event_count++;
}

static void service_event(lnx_context *c, int kind, const lnx_service *service)
{
    char label[LNX_MAX_NAME + 1], type[LNX_MAX_NAME + 1];
    label_of(service->instance, service->type, label, sizeof label);
    type_for_script(service->type, type, sizeof type);
    event_push(c, kind, label, type);
}

/* ----------------------------------------------------------------- tables */

static void txt_clear(lnx_txt *txt, int *count)
{
    int i;
    for (i = 0; i < *count; i++) {
        free(txt[i].key);
        free(txt[i].value);
    }
    *count = 0;
}

static void service_release(lnx_service *service)
{
    free(service->instance);
    free(service->type);
    free(service->host);
    txt_clear(service->txt, &service->txt_count);
}

static int service_index(lnx_context *c, const char *instance)
{
    int i;
    for (i = 0; i < c->service_count; i++)
        if (same_name(c->services[i].instance, instance))
            return i;
    return -1;
}

static void service_remove(lnx_context *c, int index)
{
    service_release(&c->services[index]);
    if (index < c->service_count - 1)
        memmove(&c->services[index], &c->services[index + 1],
                sizeof(lnx_service) * (size_t)(c->service_count - index - 1));
    c->service_count--;
}

static lnx_service *service_add(lnx_context *c, const char *instance, const char *type)
{
    lnx_service *service;
    if (c->service_count >= LNX_MAX_SERVICES)
        return NULL;
    if (c->service_count == c->service_capacity) {
        int capacity = c->service_capacity ? c->service_capacity * 2 : 16;
        lnx_service *grown =
            (lnx_service *)realloc(c->services, sizeof(lnx_service) * (size_t)capacity);
        if (!grown)
            return NULL;
        c->services = grown;
        c->service_capacity = capacity;
    }
    service = &c->services[c->service_count];
    memset(service, 0, sizeof *service);
    service->instance = copy_text(instance, strlen(instance));
    service->type = copy_text(type, strlen(type));
    if (!service->instance || !service->type) {
        service_release(service);
        return NULL;
    }
    service->first_seen = now_ms();
    c->service_count++;
    return service;
}

static lnx_host *host_find(lnx_context *c, const char *name)
{
    int i;
    for (i = 0; i < c->host_count; i++)
        if (same_name(c->hosts[i].name, name))
            return &c->hosts[i];
    return NULL;
}

static lnx_host *host_add(lnx_context *c, const char *name)
{
    lnx_host *host = host_find(c, name);
    if (host)
        return host;
    if (c->host_count >= LNX_MAX_HOSTS)
        return NULL;
    if (c->host_count == c->host_capacity) {
        int capacity = c->host_capacity ? c->host_capacity * 2 : 16;
        lnx_host *grown = (lnx_host *)realloc(c->hosts, sizeof(lnx_host) * (size_t)capacity);
        if (!grown)
            return NULL;
        c->hosts = grown;
        c->host_capacity = capacity;
    }
    host = &c->hosts[c->host_count];
    memset(host, 0, sizeof *host);
    host->name = copy_text(name, strlen(name));
    if (!host->name)
        return NULL;
    c->host_count++;
    return host;
}

/* Mark every found service on this host as changed. */
static void host_touched(lnx_context *c, const char *name)
{
    int i;
    for (i = 0; i < c->service_count; i++)
        if (c->services[i].host && same_name(c->services[i].host, name))
            c->services[i].changed = 1;
}

static void host_address(lnx_context *c, const char *name, const char *address, uint32_t ttl)
{
    lnx_host *host;
    double now = now_ms();
    int i;
    if (ttl == 0) {
        host = host_find(c, name);
        if (!host)
            return;
        for (i = 0; i < host->count; i++) {
            if (strcmp(host->addresses[i], address) == 0) {
                if (i < host->count - 1) {
                    memmove(host->addresses[i], host->addresses[i + 1],
                            sizeof host->addresses[0] * (size_t)(host->count - i - 1));
                    memmove(&host->expires[i], &host->expires[i + 1],
                            sizeof(double) * (size_t)(host->count - i - 1));
                }
                host->count--;
                host_touched(c, name);
                return;
            }
        }
        return;
    }
    host = host_add(c, name);
    if (!host)
        return;
    for (i = 0; i < host->count; i++) {
        if (strcmp(host->addresses[i], address) == 0) {
            host->expires[i] = now + (double)ttl * 1000.0;
            return;
        }
    }
    if (host->count >= LNX_MAX_ADDRESSES)
        return;
    snprintf(host->addresses[host->count], sizeof host->addresses[0], "%s", address);
    host->expires[host->count] = now + (double)ttl * 1000.0;
    host->count++;
    host_touched(c, name);
    if (host->wanted && !host->reported) {
        char shown[LNX_MAX_NAME + 1];
        size_t length = strlen(host->name);
        if (length && host->name[length - 1] == '.')
            length--;
        memcpy(shown, host->name, length);
        shown[length] = 0;
        event_push(c, LNX_EVENT_HOST, shown, "");
        host->reported = 1;
    }
}

static int type_known(lnx_context *c, const char *type)
{
    int i;
    for (i = 0; i < c->type_count; i++)
        if (same_name(c->types[i], type))
            return 1;
    return 0;
}

static void type_add(lnx_context *c, const char *type)
{
    char shown[LNX_MAX_NAME + 1];
    char *copy;
    if (type_known(c, type) || c->type_count >= LNX_MAX_TYPES)
        return;
    if (c->type_count == c->type_capacity) {
        int capacity = c->type_capacity ? c->type_capacity * 2 : 16;
        char **grown = (char **)realloc(c->types, sizeof(char *) * (size_t)capacity);
        if (!grown)
            return;
        c->types = grown;
        c->type_capacity = capacity;
    }
    copy = copy_text(type, strlen(type));
    if (!copy)
        return;
    c->types[c->type_count++] = copy;
    type_for_script(type, shown, sizeof shown);
    event_push(c, LNX_EVENT_TYPE, shown, shown);
}

static lnx_browse *browse_find(lnx_context *c, const char *type)
{
    int i;
    for (i = 0; i < c->browse_count; i++)
        if (same_name(c->browses[i].type, type))
            return &c->browses[i];
    return NULL;
}

static lnx_announce *announce_find(lnx_context *c, int id)
{
    int i;
    if (id <= 0)
        return NULL;
    for (i = 0; i < c->announce_count; i++)
        if (c->announces[i].id == id)
            return &c->announces[i];
    return NULL;
}

/* ---------------------------------------------------------------- sending */

typedef struct {
    const mdns_query_t *queries;
    size_t count;
} lnx_query_job;

static void send_query_one(lnx_context *c, uint32_t address, void *user)
{
    lnx_query_job *job = (lnx_query_job *)user;
    (void)address;
    (void)mdns_multiquery_send((int)c->sock, job->queries, job->count, g_send, sizeof g_send, 0);
}

static void send_query(lnx_context *c, const mdns_query_t *queries, size_t count)
{
    lnx_query_job job;
    job.queries = queries;
    job.count = count;
    each_interface(c, send_query_one, &job);
}

static mdns_string_t string_of(const char *text)
{
    mdns_string_t s;
    s.str = text;
    s.length = strlen(text);
    return s;
}

/* The records of one announced service, built over the context's and the
 * announce's own strings (nothing here is copied, so they are used at once).
 * records[0] PTR type->instance, [1] SRV, [2] A (if address), then TXT. */
static size_t announce_records(lnx_context *c, lnx_announce *a, uint32_t address,
                               mdns_record_t *records, size_t capacity)
{
    size_t count = 0;
    int i;
    memset(records, 0, sizeof(mdns_record_t) * capacity);
    records[count].name = string_of(a->type);
    records[count].type = MDNS_RECORDTYPE_PTR;
    records[count].data.ptr.name = string_of(a->instance);
    records[count].ttl = (uint32_t)c->ttl;
    count++;
    records[count].name = string_of(a->instance);
    records[count].type = MDNS_RECORDTYPE_SRV;
    records[count].data.srv.name = string_of(c->host_name);
    records[count].data.srv.port = (uint16_t)a->port;
    records[count].ttl = (uint32_t)c->ttl;
    count++;
    if (address) {
        records[count].name = string_of(c->host_name);
        records[count].type = MDNS_RECORDTYPE_A;
        records[count].data.a.addr.sin_family = AF_INET;
        records[count].data.a.addr.sin_addr.s_addr = address;
        records[count].ttl = (uint32_t)c->ttl;
        count++;
    }
    for (i = 0; i < a->txt_count && count < capacity; i++) {
        records[count].name = string_of(a->instance);
        records[count].type = MDNS_RECORDTYPE_TXT;
        records[count].data.txt.key = string_of(a->txt[i].key);
        records[count].data.txt.value.str = a->txt[i].value;
        records[count].data.txt.value.length = (size_t)a->txt[i].value_length;
        records[count].ttl = (uint32_t)c->ttl;
        count++;
    }
    return count;
}

#define LNX_MAX_RECORDS (3 + LNX_MAX_TXT)

typedef struct {
    lnx_announce *announce;
    int goodbye;
} lnx_announce_job;

static void send_announce_one(lnx_context *c, uint32_t address, void *user)
{
    lnx_announce_job *job = (lnx_announce_job *)user;
    mdns_record_t records[LNX_MAX_RECORDS];
    size_t count = announce_records(c, job->announce, address, records, LNX_MAX_RECORDS);
    if (job->goodbye)
        (void)mdns_goodbye_multicast((int)c->sock, g_send, sizeof g_send, records[0], NULL, 0,
                                     records + 1, count - 1);
    else
        (void)mdns_announce_multicast((int)c->sock, g_send, sizeof g_send, records[0], NULL, 0,
                                      records + 1, count - 1);
}

static void send_announce(lnx_context *c, lnx_announce *a, int goodbye)
{
    lnx_announce_job job;
    job.announce = a;
    job.goodbye = goodbye;
    each_interface(c, send_announce_one, &job);
}

/* An answer to one question: to the asker alone when it asked for that (or
 * asked from an ordinary port), otherwise to the group on every interface. */
typedef struct {
    lnx_announce *announce;
    int first;     /* index into the announce's records of the answer */
    int with_ptr;  /* 0: additional records are those after `first`; 1: all but `first` */
    mdns_record_t meta; /* used instead of the announce's records when type is set */
    int use_meta;
} lnx_answer_job;

static void send_answer_one(lnx_context *c, uint32_t address, void *user)
{
    lnx_answer_job *job = (lnx_answer_job *)user;
    mdns_record_t records[LNX_MAX_RECORDS];
    size_t count;
    if (job->use_meta) {
        (void)mdns_query_answer_multicast((int)c->sock, g_send, sizeof g_send, job->meta, NULL, 0,
                                          NULL, 0);
        return;
    }
    count = announce_records(c, job->announce, address, records, LNX_MAX_RECORDS);
    if ((size_t)job->first >= count)
        return;
    (void)mdns_query_answer_multicast((int)c->sock, g_send, sizeof g_send, records[job->first],
                                      NULL, 0, records + job->first + 1,
                                      count - (size_t)job->first - 1);
}

static void answer_question(lnx_context *c, const struct sockaddr *from, size_t from_length,
                            uint16_t query_id, uint16_t rtype, uint16_t rclass, const char *name,
                            size_t name_length)
{
    int unicast = (rclass & MDNS_UNICAST_RESPONSE) != 0;
    int i;
    if (from && from->sa_family == AF_INET) {
        struct sockaddr_in asker;
        memcpy(&asker, from, sizeof asker);
        if (ntohs(asker.sin_port) != MDNS_PORT)
            unicast = 1;
    }
    for (i = 0; i < c->announce_count; i++) {
        lnx_announce *a = &c->announces[i];
        lnx_answer_job job;
        mdns_record_t records[LNX_MAX_RECORDS];
        size_t count;
        uint32_t address;
        int first = -1;
        if (!a->started)
            continue;
        memset(&job, 0, sizeof job);
        job.announce = a;
        if (same_name_n(name, name_length, LNX_META)) {
            if (rtype != MDNS_RECORDTYPE_PTR && rtype != MDNS_RECORDTYPE_ANY)
                continue;
            job.use_meta = 1;
            job.meta.name = string_of(LNX_META);
            job.meta.type = MDNS_RECORDTYPE_PTR;
            job.meta.data.ptr.name = string_of(a->type);
            job.meta.ttl = (uint32_t)c->ttl;
            if (unicast)
                (void)mdns_query_answer_unicast((int)c->sock, from, from_length, g_send,
                                                sizeof g_send, query_id,
                                                (mdns_record_type_t)rtype, name, name_length,
                                                job.meta, NULL, 0, NULL, 0);
            else
                each_interface(c, send_answer_one, &job);
            continue;
        }
        if (same_name_n(name, name_length, a->type)) {
            if (rtype == MDNS_RECORDTYPE_PTR || rtype == MDNS_RECORDTYPE_ANY)
                first = 0;
        } else if (same_name_n(name, name_length, a->instance)) {
            if (rtype == MDNS_RECORDTYPE_SRV || rtype == MDNS_RECORDTYPE_TXT ||
                rtype == MDNS_RECORDTYPE_ANY)
                first = 1;
        } else if (same_name_n(name, name_length, c->host_name)) {
            if (rtype == MDNS_RECORDTYPE_A || rtype == MDNS_RECORDTYPE_ANY)
                first = 2;
        }
        if (first < 0)
            continue;
        job.first = first;
        if (unicast) {
            address = local_address_toward(c, from, from_length);
            count = announce_records(c, a, address, records, LNX_MAX_RECORDS);
            if ((size_t)first < count)
                (void)mdns_query_answer_unicast((int)c->sock, from, from_length, g_send,
                                                sizeof g_send, query_id,
                                                (mdns_record_type_t)rtype, name, name_length,
                                                records[first], NULL, 0, records + first + 1,
                                                count - (size_t)first - 1);
        } else {
            each_interface(c, send_answer_one, &job);
        }
        /* One host answer is enough however many services are announced. */
        if (first == 2)
            break;
    }
}

/* -------------------------------------------------------------- receiving */

static int record_callback(int sock, const struct sockaddr *from, size_t addrlen,
                           mdns_entry_type_t entry, uint16_t query_id, uint16_t rtype,
                           uint16_t rclass, uint32_t ttl, const void *data, size_t size,
                           size_t name_offset, size_t name_length, size_t record_offset,
                           size_t record_length, void *user_data)
{
    lnx_context *c = (lnx_context *)user_data;
    char name[LNX_MAX_NAME + 2], target[LNX_MAX_NAME + 2];
    mdns_string_t owner;
    size_t offset = name_offset;
    (void)sock;
    (void)name_length;

    owner = mdns_string_extract(data, size, &offset, name, sizeof name - 1);
    if (!owner.length || owner.length >= sizeof name)
        return 0;
    name[owner.length] = 0;
    if (strlen(name) != owner.length)
        return 0; /* a name with a NUL inside it is nobody's service */

    if (entry == MDNS_ENTRYTYPE_QUESTION) {
        /* mdns.h hands over the question a RESPONSE repeats too; answering
         * that would be two machines answering each other for ever. */
        uint16_t flags = 0;
        if (size >= 4)
            flags = (uint16_t)((((const uint8_t *)data)[2] << 8) | ((const uint8_t *)data)[3]);
        if (flags & 0x8000)
            return 0;
        if (c->legacy)
            return 0;
        answer_question(c, from, addrlen, query_id, rtype, rclass, name, owner.length);
        return 0;
    }

    if (rtype == MDNS_RECORDTYPE_PTR) {
        mdns_string_t pointed =
            mdns_record_parse_ptr(data, size, record_offset, record_length, target,
                                  sizeof target - 1);
        if (!pointed.length || pointed.length >= sizeof target)
            return 0;
        target[pointed.length] = 0;
        if (strlen(target) != pointed.length)
            return 0;
        if (same_name(name, LNX_META)) {
            if (ttl && browse_find(c, LNX_META))
                type_add(c, target);
            return 0;
        }
        if (!browse_find(c, name) || !ends_with_name(target, name) ||
            strlen(target) <= strlen(name) + 1)
            return 0;
        {
            int index = service_index(c, target);
            if (ttl == 0) {
                if (index >= 0) {
                    if (c->services[index].reported)
                        service_event(c, LNX_EVENT_LOST, &c->services[index]);
                    service_remove(c, index);
                }
                return 0;
            }
            if (index < 0) {
                lnx_service *service = service_add(c, target, name);
                if (!service)
                    return 0;
                index = c->service_count - 1;
            }
            c->services[index].expires = now_ms() + (double)ttl * 1000.0;
        }
        return 0;
    }

    if (rtype == MDNS_RECORDTYPE_SRV) {
        int index = service_index(c, name);
        mdns_record_srv_t srv;
        if (index < 0 || ttl == 0)
            return 0;
        srv = mdns_record_parse_srv(data, size, record_offset, record_length, target,
                                    sizeof target - 1);
        if (!srv.name.length || srv.name.length >= sizeof target)
            return 0;
        target[srv.name.length] = 0;
        if (strlen(target) != srv.name.length)
            return 0;
        if (!c->services[index].host || !same_name(c->services[index].host, target) ||
            c->services[index].port != (int)srv.port) {
            char *host = copy_text(target, strlen(target));
            if (!host)
                return 0;
            free(c->services[index].host);
            c->services[index].host = host;
            c->services[index].port = (int)srv.port;
            c->services[index].changed = 1;
        }
        return 0;
    }

    if (rtype == MDNS_RECORDTYPE_TXT) {
        static mdns_record_txt_t parsed[LNX_MAX_TXT];
        int index = service_index(c, name);
        lnx_service *service;
        size_t count, i;
        int same;
        if (index < 0 || ttl == 0)
            return 0;
        service = &c->services[index];
        count = mdns_record_parse_txt(data, size, record_offset, record_length, parsed,
                                      LNX_MAX_TXT);
        same = ((int)count == service->txt_count);
        for (i = 0; same && i < count; i++) {
            if (strlen(service->txt[i].key) != parsed[i].key.length ||
                memcmp(service->txt[i].key, parsed[i].key.str, parsed[i].key.length) != 0 ||
                (size_t)service->txt[i].value_length != parsed[i].value.length ||
                (parsed[i].value.length &&
                 memcmp(service->txt[i].value, parsed[i].value.str, parsed[i].value.length) != 0))
                same = 0;
        }
        if (same)
            return 0;
        txt_clear(service->txt, &service->txt_count);
        for (i = 0; i < count; i++) {
            lnx_txt *slot = &service->txt[service->txt_count];
            slot->key = copy_text(parsed[i].key.str, parsed[i].key.length);
            slot->value = copy_text(parsed[i].value.length ? parsed[i].value.str : "",
                                    parsed[i].value.length);
            slot->value_length = (int)parsed[i].value.length;
            if (!slot->key || !slot->value) {
                free(slot->key);
                free(slot->value);
                break;
            }
            service->txt_count++;
        }
        service->changed = 1;
        return 0;
    }

    if (rtype == MDNS_RECORDTYPE_A) {
        struct sockaddr_in address;
        char text[48];
        if (record_length != 4)
            return 0;
        memset(&address, 0, sizeof address);
        mdns_record_parse_a(data, size, record_offset, record_length, &address);
        if (!inet_ntop(AF_INET, &address.sin_addr, text, sizeof text))
            return 0;
        host_address(c, name, text, ttl);
        return 0;
    }

    if (rtype == MDNS_RECORDTYPE_AAAA) {
        struct sockaddr_in6 address;
        char text[48];
        if (record_length != 16)
            return 0;
        memset(&address, 0, sizeof address);
        mdns_record_parse_aaaa(data, size, record_offset, record_length, &address);
        if (!inet_ntop(AF_INET6, &address.sin6_addr, text, sizeof text))
            return 0;
        host_address(c, name, text, ttl);
        return 0;
    }
    return 0;
}

/* ---------------------------------------------------------------- the poll */

static void poll_browses(lnx_context *c, double now)
{
    int i, j;
    for (i = 0; i < c->browse_count; i++) {
        lnx_browse *browse = &c->browses[i];
        mdns_query_t query;
        double limit = 60000.0;
        if (now < browse->next_query)
            continue;
        query.type = MDNS_RECORDTYPE_PTR;
        query.name = browse->type;
        query.length = strlen(browse->type);
        send_query(c, &query, 1);
        /* 1, 2, 4 ... 60 seconds apart, and never slower than half the time
         * the soonest-expiring service of this type has left, so a service
         * that is still there is heard again before it is dropped. */
        browse->interval = browse->interval < 1000.0 ? 1000.0 : browse->interval * 2.0;
        for (j = 0; j < c->service_count; j++) {
            if (same_name(c->services[j].type, browse->type)) {
                double left = (c->services[j].expires - now) / 2.0;
                if (left < limit)
                    limit = left;
            }
        }
        if (limit < 1000.0)
            limit = 1000.0;
        if (browse->interval > limit)
            browse->interval = limit;
        browse->next_query = now + browse->interval;
    }
}

static void poll_services(lnx_context *c, double now)
{
    int i;
    for (i = c->service_count - 1; i >= 0; i--) {
        lnx_service *service = &c->services[i];
        lnx_host *host;
        if (now >= service->expires) {
            if (service->reported)
                service_event(c, LNX_EVENT_LOST, service);
            service_remove(c, i);
            continue;
        }
        host = service->host ? host_find(c, service->host) : NULL;
        if (!service->host) {
            /* Heard of, but not where it is: ask for the rest. */
            if (now >= service->next_resolve && service->resolve_tries < 6) {
                mdns_query_t queries[2];
                queries[0].type = MDNS_RECORDTYPE_SRV;
                queries[0].name = service->instance;
                queries[0].length = strlen(service->instance);
                queries[1].type = MDNS_RECORDTYPE_TXT;
                queries[1].name = service->instance;
                queries[1].length = strlen(service->instance);
                send_query(c, queries, 2);
                service->resolve_tries++;
                service->next_resolve = now + 500.0 * (double)(1 << service->resolve_tries);
            }
            continue;
        }
        if ((!host || host->count == 0) && now >= service->next_resolve &&
            service->resolve_tries < 6) {
            mdns_query_t queries[2];
            queries[0].type = MDNS_RECORDTYPE_A;
            queries[0].name = service->host;
            queries[0].length = strlen(service->host);
            queries[1].type = MDNS_RECORDTYPE_AAAA;
            queries[1].name = service->host;
            queries[1].length = strlen(service->host);
            send_query(c, queries, 2);
            service->resolve_tries++;
            service->next_resolve = now + 500.0 * (double)(1 << service->resolve_tries);
        }
        if (!service->reported) {
            /* FOUND once the host and port are known and an address is, or
             * after two seconds without one (the stack can still try the
             * host name). */
            if ((host && host->count > 0) || now - service->first_seen >= 2000.0) {
                service_event(c, LNX_EVENT_FOUND, service);
                service->reported = 1;
                service->changed = 0;
            }
        } else if (service->changed) {
            service_event(c, LNX_EVENT_UPDATED, service);
            service->changed = 0;
        }
    }
}

static void poll_hosts(lnx_context *c, double now)
{
    int i, j;
    for (i = c->host_count - 1; i >= 0; i--) {
        lnx_host *host = &c->hosts[i];
        for (j = host->count - 1; j >= 0; j--) {
            if (now >= host->expires[j]) {
                if (j < host->count - 1) {
                    memmove(host->addresses[j], host->addresses[j + 1],
                            sizeof host->addresses[0] * (size_t)(host->count - j - 1));
                    memmove(&host->expires[j], &host->expires[j + 1],
                            sizeof(double) * (size_t)(host->count - j - 1));
                }
                host->count--;
                host_touched(c, host->name);
            }
        }
        if (host->wanted && host->count == 0 && now >= host->next_query && host->tries < 8) {
            mdns_query_t queries[2];
            queries[0].type = MDNS_RECORDTYPE_A;
            queries[0].name = host->name;
            queries[0].length = strlen(host->name);
            queries[1].type = MDNS_RECORDTYPE_AAAA;
            queries[1].name = host->name;
            queries[1].length = strlen(host->name);
            send_query(c, queries, 2);
            host->tries++;
            host->next_query = now + 250.0 * (double)(1 << host->tries);
        }
        if (host->count == 0 && !host->wanted) {
            /* Nobody asked for it and nothing is known of it: forget it. */
            free(host->name);
            if (i < c->host_count - 1)
                memmove(&c->hosts[i], &c->hosts[i + 1],
                        sizeof(lnx_host) * (size_t)(c->host_count - i - 1));
            c->host_count--;
        }
    }
}

static void poll_announces(lnx_context *c, double now)
{
    int i;
    for (i = 0; i < c->announce_count; i++) {
        lnx_announce *a = &c->announces[i];
        if (!a->started || a->announces_left <= 0 || now < a->next_announce)
            continue;
        send_announce(c, a, 0);
        a->announces_left--;
        a->next_announce = now + 1000.0;
    }
}

/* ------------------------------------------------------------ the exports */

LNX_API int lnx_abi_version(void)
{
    return LNX_ABI_VERSION;
}

LNX_API const char *lnx_library_version(void)
{
    snprintf(g_version, sizeof g_version, "lanxt ABI %d; mdns %s", LNX_ABI_VERSION,
             LNX_MDNS_VERSION);
    return g_version;
}

LNX_API const char *lnx_last_error(void)
{
    return g_error;
}

LNX_API int lnx_text_length(const char *text)
{
    size_t length = text ? strlen(text) : 0;
    return length > 0x7FFFFFFF ? 0x7FFFFFFF : (int)length;
}

static void context_destroy(lnx_context *c)
{
    int i;
    /* Say goodbye for whatever is still announced, so other machines drop
     * it now and not when its time runs out. */
    for (i = 0; i < c->announce_count; i++)
        if (c->announces[i].started && c->sock != LNX_NO_SOCKET)
            send_announce(c, &c->announces[i], 1);
    if (c->sock != LNX_NO_SOCKET)
        lnx_close_socket(c->sock);
    c->sock = LNX_NO_SOCKET;
    c->port = 0;
    for (i = 0; i < c->service_count; i++)
        service_release(&c->services[i]);
    free(c->services);
    for (i = 0; i < c->host_count; i++)
        free(c->hosts[i].name);
    free(c->hosts);
    for (i = 0; i < c->type_count; i++)
        free(c->types[i]);
    free(c->types);
    for (i = 0; i < c->browse_count; i++)
        free(c->browses[i].type);
    for (i = 0; i < c->announce_count; i++) {
        free(c->announces[i].label);
        free(c->announces[i].type);
        free(c->announces[i].instance);
        txt_clear(c->announces[i].txt, &c->announces[i].txt_count);
    }
    for (i = 0; i < c->event_count; i++)
        event_clear(&c->events[(c->event_head + i) % c->event_capacity]);
    free(c->events);
    event_clear(&c->current);
    free(c->host_name);
    free(c->scratch);
    {
        int generation = c->generation;
        memset(c, 0, sizeof *c);
        c->generation = generation;
        c->sock = LNX_NO_SOCKET;
    }
}

/* The machine's own name as an mDNS host: "mymachine.local.". */
static char *machine_host_name(void)
{
    char raw[256], clean[LNX_MAX_LABEL + 1], full[LNX_MAX_LABEL + 16];
    size_t i, length = 0;
    raw[0] = 0;
    if (gethostname(raw, sizeof raw - 1) != 0)
        raw[0] = 0;
    raw[sizeof raw - 1] = 0;
    for (i = 0; raw[i] && raw[i] != '.' && length < LNX_MAX_LABEL; i++) {
        unsigned char ch = (unsigned char)raw[i];
        if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') ||
            ch == '-' || ch >= 128)
            clean[length++] = (char)ch;
        else
            clean[length++] = '-';
    }
    clean[length] = 0;
    if (!length)
        snprintf(clean, sizeof clean, "xtalk");
    snprintf(full, sizeof full, "%s.local.", clean);
    return copy_text(full, strlen(full));
}

LNX_API int lnx_context_open(int mode)
{
    int slot;
    lnx_context *c;
    clear_error();
    if (mode != 0 && mode != 1) {
        set_error("a context is opened in mode 0 (the network) or 1 (loopback), not %d", mode);
        return 0;
    }
    if (!sockets_start())
        return 0;
    for (slot = 0; slot < LNX_MAX_HANDLES; slot++)
        if (!g_contexts[slot].in_use)
            break;
    if (slot == LNX_MAX_HANDLES) {
        set_error("too many lanxt contexts are open (%d at most)", LNX_MAX_HANDLES);
        return 0;
    }
    c = &g_contexts[slot];
    {
        int generation = c->generation;
        memset(c, 0, sizeof *c);
        c->generation = (generation + 1) & 0x3FFFFF;
        if (c->generation == 0)
            c->generation = 1;
    }
    c->sock = LNX_NO_SOCKET;
    c->mode = mode;
    c->ttl = LNX_DEFAULT_TTL;
    c->next_announce_id = 1;
    c->host_name = machine_host_name();
    if (!c->host_name) {
        set_error("out of memory");
        return 0;
    }
    if (!socket_open(c)) {
        free(c->host_name);
        c->host_name = NULL;
        return 0;
    }
    c->in_use = 1;
    interfaces_scan(c);
    return handle_of(slot, c->generation);
}

LNX_API void lnx_context_close(int handle)
{
    lnx_context *c = context_of(handle);
    if (c)
        context_destroy(c);
}

LNX_API int lnx_context_is_valid(int handle)
{
    return context_of(handle) != NULL;
}

LNX_API int lnx_context_open_count(void)
{
    int i, count = 0;
    for (i = 0; i < LNX_MAX_HANDLES; i++)
        if (g_contexts[i].in_use)
            count++;
    return count;
}

/* The UDP port on 127.0.0.1 a loopback context listens on (a test can send
 * it DNS packets of its own making); 0 for a network context. */
LNX_API int lnx_loopback_port(int handle)
{
    lnx_context *c = context_of(handle);
    return (c && c->mode == 1) ? c->port : 0;
}

/* 1 when this context can announce services: a network context that could
 * not share port 5353 can only browse. */
LNX_API int lnx_can_announce(int handle)
{
    lnx_context *c = context_of(handle);
    return (c && !c->legacy) ? 1 : 0;
}

LNX_API int lnx_interface_count(int handle)
{
    lnx_context *c = context_of(handle);
    return c ? c->interface_count : 0;
}

LNX_API const char *lnx_interface_address(int handle, int index)
{
    lnx_context *c = context_of(handle);
    char text[48];
    struct in_addr address;
    if (!c)
        return "";
    if (index < 0 || index >= c->interface_count)
        return scratch_set(c, "");
    address.s_addr = c->interfaces[index];
    if (!inet_ntop(AF_INET, &address, text, sizeof text))
        text[0] = 0;
    return scratch_set(c, text);
}

LNX_API const char *lnx_host_name(int handle)
{
    lnx_context *c = context_of(handle);
    char shown[LNX_MAX_NAME + 1];
    size_t length;
    if (!c)
        return "";
    length = strlen(c->host_name);
    if (length && c->host_name[length - 1] == '.')
        length--;
    memcpy(shown, c->host_name, length);
    shown[length] = 0;
    return scratch_set(c, shown);
}

/* The host name this context's announcements carry. Refused while a service
 * is announced: other machines would be left holding the old name. */
LNX_API int lnx_set_host_name(int handle, const char *name)
{
    lnx_context *c = context_or_error(handle);
    char full[LNX_MAX_NAME + 16];
    char *copy;
    int i;
    if (!c)
        return 0;
    clear_error();
    if (!host_normalize(name, full, sizeof full))
        return 0;
    if (strchr(full, '.') != full + strlen(full) - 7) {
        set_error("a host name is one label, such as mymachine (not \"%s\")", name);
        return 0;
    }
    for (i = 0; i < c->announce_count; i++) {
        if (c->announces[i].started) {
            set_error("the host name cannot change while a service is announced");
            return 0;
        }
    }
    copy = copy_text(full, strlen(full));
    if (!copy) {
        set_error("out of memory");
        return 0;
    }
    free(c->host_name);
    c->host_name = copy;
    return 1;
}

LNX_API int lnx_set_ttl(int handle, int seconds)
{
    lnx_context *c = context_or_error(handle);
    if (!c)
        return 0;
    clear_error();
    if (seconds < 1 || seconds > LNX_MAX_TTL) {
        set_error("the time to live is 1 to %d seconds, not %d", LNX_MAX_TTL, seconds);
        return 0;
    }
    c->ttl = seconds;
    return 1;
}

LNX_API int lnx_ttl(int handle)
{
    lnx_context *c = context_of(handle);
    return c ? c->ttl : 0;
}

/* Read what has arrived, answer what was asked, ask again what is due and
 * drop what has run out. Returns the number of events waiting. */
LNX_API int lnx_poll(int handle)
{
    lnx_context *c = context_or_error(handle);
    double now;
    int read = 0;
    if (!c)
        return 0;
    clear_error();
    now = now_ms();
    if (now >= c->next_interface_scan)
        interfaces_scan(c);
    while (read < LNX_MAX_DATAGRAMS && socket_readable(c)) {
        (void)mdns_socket_listen((int)c->sock, g_receive, 9000, record_callback, c);
        read++;
    }
    now = now_ms();
    poll_announces(c, now);
    poll_browses(c, now);
    poll_hosts(c, now);
    poll_services(c, now);
    return c->event_count;
}

/* ------------------------------------------------------------- browsing */

static int browse_start(lnx_context *c, const char *type)
{
    lnx_browse *browse;
    if (browse_find(c, type))
        return 1;
    if (c->browse_count >= LNX_MAX_BROWSES) {
        set_error("too many service types are being browsed (%d at most)", LNX_MAX_BROWSES);
        return 0;
    }
    browse = &c->browses[c->browse_count];
    memset(browse, 0, sizeof *browse);
    browse->type = copy_text(type, strlen(type));
    if (!browse->type) {
        set_error("out of memory");
        return 0;
    }
    c->browse_count++;
    return 1;
}

static int browse_stop(lnx_context *c, const char *type)
{
    lnx_browse *browse = browse_find(c, type);
    int index, i;
    if (!browse)
        return 0;
    index = (int)(browse - c->browses);
    free(browse->type);
    if (index < c->browse_count - 1)
        memmove(&c->browses[index], &c->browses[index + 1],
                sizeof(lnx_browse) * (size_t)(c->browse_count - index - 1));
    c->browse_count--;
    /* What was found for it is forgotten, with no LOST events: the stack
     * stopped listening. */
    for (i = c->service_count - 1; i >= 0; i--)
        if (same_name(c->services[i].type, type))
            service_remove(c, i);
    return 1;
}

LNX_API int lnx_browse_start(int handle, const char *type)
{
    lnx_context *c = context_or_error(handle);
    char full[LNX_MAX_NAME + 16];
    if (!c)
        return 0;
    clear_error();
    if (!type_normalize(type, full, sizeof full))
        return 0;
    return browse_start(c, full);
}

LNX_API int lnx_browse_stop(int handle, const char *type)
{
    lnx_context *c = context_or_error(handle);
    char full[LNX_MAX_NAME + 16];
    if (!c)
        return 0;
    clear_error();
    if (!type_normalize(type, full, sizeof full))
        return 0;
    return browse_stop(c, full);
}

LNX_API int lnx_browse_count(int handle)
{
    lnx_context *c = context_of(handle);
    int i, count = 0;
    if (!c)
        return 0;
    for (i = 0; i < c->browse_count; i++)
        if (!same_name(c->browses[i].type, LNX_META))
            count++;
    return count;
}

/* Ask which service TYPES are on the network at all. */
LNX_API int lnx_browse_types_start(int handle)
{
    lnx_context *c = context_or_error(handle);
    if (!c)
        return 0;
    clear_error();
    return browse_start(c, LNX_META);
}

LNX_API int lnx_browse_types_stop(int handle)
{
    lnx_context *c = context_or_error(handle);
    int i;
    if (!c)
        return 0;
    clear_error();
    if (!browse_stop(c, LNX_META))
        return 0;
    for (i = 0; i < c->type_count; i++)
        free(c->types[i]);
    c->type_count = 0;
    return 1;
}

LNX_API int lnx_type_count(int handle)
{
    lnx_context *c = context_of(handle);
    return c ? c->type_count : 0;
}

LNX_API const char *lnx_type_name(int handle, int index)
{
    lnx_context *c = context_of(handle);
    char shown[LNX_MAX_NAME + 1];
    if (!c)
        return "";
    if (index < 0 || index >= c->type_count)
        return scratch_set(c, "");
    type_for_script(c->types[index], shown, sizeof shown);
    return scratch_set(c, shown);
}

/* ------------------------------------------------------------- services */

/* Only a service whose FOUND event has been queued is counted or read: the
 * list a stack sees is the list its events described. Indexes are 0-based
 * and hold until the next lnx_poll. */
static lnx_service *service_at(lnx_context *c, int index)
{
    int i, seen = 0;
    if (index < 0)
        return NULL;
    for (i = 0; i < c->service_count; i++) {
        if (!c->services[i].reported)
            continue;
        if (seen == index)
            return &c->services[i];
        seen++;
    }
    return NULL;
}

LNX_API int lnx_service_count(int handle)
{
    lnx_context *c = context_of(handle);
    int i, count = 0;
    if (!c)
        return 0;
    for (i = 0; i < c->service_count; i++)
        if (c->services[i].reported)
            count++;
    return count;
}

/* The index + 1 of the service of this name and type, or 0. */
LNX_API int lnx_service_find(int handle, const char *name, const char *type)
{
    lnx_context *c = context_or_error(handle);
    char full[LNX_MAX_NAME + 16], instance[2 * LNX_MAX_NAME + 32];
    int i, seen = 0;
    if (!c)
        return 0;
    clear_error();
    if (!name || !name[0] || strlen(name) > LNX_MAX_NAME) {
        set_error("a service name is needed");
        return 0;
    }
    if (!type_normalize(type, full, sizeof full))
        return 0;
    snprintf(instance, sizeof instance, "%s.%s", name, full);
    for (i = 0; i < c->service_count; i++) {
        if (!c->services[i].reported)
            continue;
        seen++;
        if (same_name(c->services[i].instance, instance))
            return seen;
    }
    return 0;
}

/* 1 when the service at this index is of this type (spelled any way a type
 * may be). */
LNX_API int lnx_service_matches(int handle, int index, const char *type)
{
    lnx_context *c = context_of(handle);
    lnx_service *service;
    char full[LNX_MAX_NAME + 16];
    if (!c)
        return 0;
    clear_error();
    service = service_at(c, index);
    if (!service || !type_normalize(type, full, sizeof full))
        return 0;
    return same_name(service->type, full);
}

LNX_API const char *lnx_service_name(int handle, int index)
{
    lnx_context *c = context_of(handle);
    lnx_service *service;
    char label[LNX_MAX_NAME + 1];
    if (!c)
        return "";
    service = service_at(c, index);
    if (!service)
        return scratch_set(c, "");
    label_of(service->instance, service->type, label, sizeof label);
    return scratch_set(c, label);
}

LNX_API const char *lnx_service_type(int handle, int index)
{
    lnx_context *c = context_of(handle);
    lnx_service *service;
    char shown[LNX_MAX_NAME + 1];
    if (!c)
        return "";
    service = service_at(c, index);
    if (!service)
        return scratch_set(c, "");
    type_for_script(service->type, shown, sizeof shown);
    return scratch_set(c, shown);
}

LNX_API const char *lnx_service_host(int handle, int index)
{
    lnx_context *c = context_of(handle);
    lnx_service *service;
    char shown[LNX_MAX_NAME + 1];
    size_t length;
    if (!c)
        return "";
    service = service_at(c, index);
    if (!service || !service->host)
        return scratch_set(c, "");
    length = strlen(service->host);
    if (length && service->host[length - 1] == '.')
        length--;
    if (length > LNX_MAX_NAME)
        length = LNX_MAX_NAME;
    memcpy(shown, service->host, length);
    shown[length] = 0;
    return scratch_set(c, shown);
}

LNX_API int lnx_service_port(int handle, int index)
{
    lnx_context *c = context_of(handle);
    lnx_service *service = c ? service_at(c, index) : NULL;
    return service ? service->port : 0;
}

LNX_API int lnx_service_address_count(int handle, int index)
{
    lnx_context *c = context_of(handle);
    lnx_service *service = c ? service_at(c, index) : NULL;
    lnx_host *host = (service && service->host) ? host_find(c, service->host) : NULL;
    return host ? host->count : 0;
}

LNX_API const char *lnx_service_address(int handle, int index, int which)
{
    lnx_context *c = context_of(handle);
    lnx_service *service;
    lnx_host *host;
    if (!c)
        return "";
    service = service_at(c, index);
    host = (service && service->host) ? host_find(c, service->host) : NULL;
    if (!host || which < 0 || which >= host->count)
        return scratch_set(c, "");
    return scratch_set(c, host->addresses[which]);
}

LNX_API int lnx_service_txt_count(int handle, int index)
{
    lnx_context *c = context_of(handle);
    lnx_service *service = c ? service_at(c, index) : NULL;
    return service ? service->txt_count : 0;
}

LNX_API const char *lnx_service_txt_key(int handle, int index, int which)
{
    lnx_context *c = context_of(handle);
    lnx_service *service;
    if (!c)
        return "";
    service = service_at(c, index);
    if (!service || which < 0 || which >= service->txt_count)
        return scratch_set(c, "");
    return scratch_set(c, service->txt[which].key);
}

/* A TXT value is bytes (it may hold anything): a pointer and its length. */
LNX_API const char *lnx_service_txt_value(int handle, int index, int which)
{
    lnx_context *c = context_of(handle);
    lnx_service *service = c ? service_at(c, index) : NULL;
    if (!service || which < 0 || which >= service->txt_count)
        return "";
    return service->txt[which].value;
}

LNX_API int lnx_service_txt_value_length(int handle, int index, int which)
{
    lnx_context *c = context_of(handle);
    lnx_service *service = c ? service_at(c, index) : NULL;
    if (!service || which < 0 || which >= service->txt_count)
        return 0;
    return service->txt[which].value_length;
}

/* ---------------------------------------------------------------- hosts */

/* Ask for the addresses of a host by its .local name. A HOST event follows
 * when one is known. */
LNX_API int lnx_resolve_start(int handle, const char *name)
{
    lnx_context *c = context_or_error(handle);
    char full[LNX_MAX_NAME + 16];
    lnx_host *host;
    if (!c)
        return 0;
    clear_error();
    if (!host_normalize(name, full, sizeof full))
        return 0;
    host = host_add(c, full);
    if (!host) {
        set_error("too many hosts are being followed (%d at most)", LNX_MAX_HOSTS);
        return 0;
    }
    host->wanted = 1;
    host->reported = 0;
    host->tries = 0;
    host->next_query = 0;
    if (host->count > 0) {
        char shown[LNX_MAX_NAME + 1];
        size_t length = strlen(host->name) - 1;
        memcpy(shown, host->name, length);
        shown[length] = 0;
        event_push(c, LNX_EVENT_HOST, shown, "");
        host->reported = 1;
    }
    return 1;
}

LNX_API int lnx_host_address_count(int handle, const char *name)
{
    lnx_context *c = context_of(handle);
    char full[LNX_MAX_NAME + 16];
    lnx_host *host;
    if (!c)
        return 0;
    clear_error();
    if (!host_normalize(name, full, sizeof full))
        return 0;
    host = host_find(c, full);
    return host ? host->count : 0;
}

LNX_API const char *lnx_host_address(int handle, const char *name, int which)
{
    lnx_context *c = context_of(handle);
    char full[LNX_MAX_NAME + 16];
    lnx_host *host;
    if (!c)
        return "";
    clear_error();
    if (!host_normalize(name, full, sizeof full))
        return scratch_set(c, "");
    host = host_find(c, full);
    if (!host || which < 0 || which >= host->count)
        return scratch_set(c, "");
    return scratch_set(c, host->addresses[which]);
}

/* ------------------------------------------------------------ announcing */

/* Make a service to announce: its name ("Seth's Chat"), type ("_chat._tcp")
 * and the port it listens on. Nothing is sent until lnx_announce_start, so
 * TXT entries can be added first. Returns its id, or 0. */
LNX_API int lnx_announce_create(int handle, const char *name, const char *type, int port)
{
    lnx_context *c = context_or_error(handle);
    char full[LNX_MAX_NAME + 16], instance[LNX_MAX_NAME + 80];
    lnx_announce *a;
    size_t length, i;
    if (!c)
        return 0;
    clear_error();
    if (c->legacy) {
        set_error("this context cannot announce: another program holds the mDNS port (5353) "
                  "and does not share it");
        return 0;
    }
    if (!type_normalize(type, full, sizeof full))
        return 0;
    length = name ? strlen(name) : 0;
    if (length == 0 || length > LNX_MAX_LABEL) {
        set_error("a service name is 1 to %d bytes long", LNX_MAX_LABEL);
        return 0;
    }
    for (i = 0; i < length; i++) {
        unsigned char ch = (unsigned char)name[i];
        if (ch == '.' || ch < ' ' || ch == 127) {
            set_error("a service name has no full stop and no control character in it");
            return 0;
        }
    }
    if (port < 1 || port > 65535) {
        set_error("a port is 1 to 65535, not %d", port);
        return 0;
    }
    if (c->announce_count >= LNX_MAX_ANNOUNCES) {
        set_error("too many services are announced (%d at most)", LNX_MAX_ANNOUNCES);
        return 0;
    }
    snprintf(instance, sizeof instance, "%s.%s", name, full);
    if (strlen(instance) > LNX_MAX_NAME - 1) {
        set_error("the service name and type together are too long");
        return 0;
    }
    for (i = 0; i < (size_t)c->announce_count; i++) {
        if (same_name(c->announces[i].instance, instance)) {
            set_error("this context already announces \"%s\" of that type", name);
            return 0;
        }
    }
    a = &c->announces[c->announce_count];
    memset(a, 0, sizeof *a);
    a->label = copy_text(name, length);
    a->type = copy_text(full, strlen(full));
    a->instance = copy_text(instance, strlen(instance));
    if (!a->label || !a->type || !a->instance) {
        free(a->label);
        free(a->type);
        free(a->instance);
        set_error("out of memory");
        return 0;
    }
    a->port = port;
    a->id = c->next_announce_id++;
    c->announce_count++;
    return a->id;
}

/* Add or replace one TXT entry (a key and a value of bytes) of a service.
 * Other machines are told at once if the service is already announced. */
LNX_API int lnx_announce_set_txt(int handle, int id, const char *key, const char *value,
                                 int length)
{
    lnx_context *c = context_or_error(handle);
    lnx_announce *a;
    size_t key_length, i;
    char *key_copy, *value_copy;
    int slot = -1, bytes;
    if (!c)
        return 0;
    clear_error();
    a = announce_find(c, id);
    if (!a) {
        set_error("not a service this context announces: %d", id);
        return 0;
    }
    key_length = key ? strlen(key) : 0;
    if (key_length == 0 || key_length > 63) {
        set_error("a TXT key is 1 to 63 bytes long");
        return 0;
    }
    for (i = 0; i < key_length; i++) {
        unsigned char ch = (unsigned char)key[i];
        if (ch < 0x20 || ch > 0x7E || ch == '=') {
            set_error("a TXT key is printable ASCII with no = in it");
            return 0;
        }
    }
    if (length < 0 || (length > 0 && !value) || key_length + 1 + (size_t)length > 255) {
        set_error("a TXT key and its value are 254 bytes together at most");
        return 0;
    }
    for (i = 0; i < (size_t)a->txt_count; i++)
        if (same_name(a->txt[i].key, key))
            slot = (int)i;
    bytes = a->txt_bytes + (int)key_length + length + 2;
    if (slot >= 0)
        bytes -= (int)strlen(a->txt[slot].key) + a->txt[slot].value_length + 2;
    if (slot < 0 && a->txt_count >= LNX_MAX_TXT) {
        set_error("a service has %d TXT entries at most", LNX_MAX_TXT);
        return 0;
    }
    if (bytes > LNX_MAX_TXT_BYTES) {
        set_error("a service's TXT entries are %d bytes together at most", LNX_MAX_TXT_BYTES);
        return 0;
    }
    key_copy = copy_text(key, key_length);
    value_copy = copy_text(length ? value : "", (size_t)length);
    if (!key_copy || !value_copy) {
        free(key_copy);
        free(value_copy);
        set_error("out of memory");
        return 0;
    }
    if (slot < 0)
        slot = a->txt_count++;
    else {
        free(a->txt[slot].key);
        free(a->txt[slot].value);
    }
    a->txt[slot].key = key_copy;
    a->txt[slot].value = value_copy;
    a->txt[slot].value_length = length;
    a->txt_bytes = bytes;
    if (a->started) {
        a->announces_left = 2;
        a->next_announce = 0;
    }
    return 1;
}

LNX_API int lnx_announce_start(int handle, int id)
{
    lnx_context *c = context_or_error(handle);
    lnx_announce *a;
    if (!c)
        return 0;
    clear_error();
    a = announce_find(c, id);
    if (!a) {
        set_error("not a service this context announces: %d", id);
        return 0;
    }
    a->started = 1;
    a->announces_left = 2;
    a->next_announce = 0;
    send_announce(c, a, 0);
    a->announces_left--;
    a->next_announce = now_ms() + 1000.0;
    return 1;
}

/* Stop announcing a service and tell other machines it has gone. */
LNX_API int lnx_announce_stop(int handle, int id)
{
    lnx_context *c = context_or_error(handle);
    lnx_announce *a;
    int index;
    if (!c)
        return 0;
    clear_error();
    a = announce_find(c, id);
    if (!a) {
        set_error("not a service this context announces: %d", id);
        return 0;
    }
    if (a->started)
        send_announce(c, a, 1);
    index = (int)(a - c->announces);
    free(a->label);
    free(a->type);
    free(a->instance);
    txt_clear(a->txt, &a->txt_count);
    if (index < c->announce_count - 1)
        memmove(&c->announces[index], &c->announces[index + 1],
                sizeof(lnx_announce) * (size_t)(c->announce_count - index - 1));
    c->announce_count--;
    return 1;
}

LNX_API int lnx_announce_count(int handle)
{
    lnx_context *c = context_of(handle);
    int i, count = 0;
    if (!c)
        return 0;
    for (i = 0; i < c->announce_count; i++)
        if (c->announces[i].started)
            count++;
    return count;
}

/* ---------------------------------------------------------------- events */

LNX_API int lnx_event_count(int handle)
{
    lnx_context *c = context_of(handle);
    return c ? c->event_count : 0;
}

/* Take the oldest event: returns its kind (0 when there is none), and
 * lnx_event_name / lnx_event_type then read it until the next call. */
LNX_API int lnx_event_next(int handle)
{
    lnx_context *c = context_of(handle);
    if (!c)
        return 0;
    event_clear(&c->current);
    if (c->event_count == 0)
        return 0;
    c->current = c->events[c->event_head];
    c->event_head = (c->event_head + 1) % c->event_capacity;
    c->event_count--;
    return c->current.kind;
}

LNX_API const char *lnx_event_name(int handle)
{
    lnx_context *c = context_of(handle);
    return (c && c->current.name) ? c->current.name : "";
}

LNX_API const char *lnx_event_type(int handle)
{
    lnx_context *c = context_of(handle);
    return (c && c->current.type) ? c->current.type : "";
}

LNX_API double lnx_events_dropped(int handle)
{
    lnx_context *c = context_of(handle);
    return c ? c->events_dropped : 0.0;
}
