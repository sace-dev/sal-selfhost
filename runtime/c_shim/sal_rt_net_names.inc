// Hosts and their addresses. An address is read right here, and a name is
// looked up on a thread for calls that block.
#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>

typedef union {
    struct sockaddr any;
    struct sockaddr_in four;
    struct sockaddr_in6 six;
} SocketAddress;

enum { MOST_ADDRESSES = 8, NAME_BYTES = 256 };
typedef struct {
    char name[NAME_BYTES];
    in_port_t port; // In network order.
    int count;
    SocketAddress found[MOST_ADDRESSES];
} HostLookup;

typedef struct {
    BlockingJob job;
    HostLookup lookup;
} LookupJob;

static socklen_t address_length(const SocketAddress *address) {
    return address->any.sa_family == AF_INET6 ? sizeof(address->six) : sizeof(address->four);
}

// False if no host can have this name. None are found if it has to be looked up.
static SAL_NOINLINE bool read_host(HostLookup *lookup, int64_t host, const char *otherwise) {
    StringView text;
    if (!view_string(&text, host) || text.length >= NAME_BYTES || memchr(text.data, 0, text.length)) return false;
    if (text.length) memcpy(lookup->name, text.data, text.length);
    else strcpy(lookup->name, otherwise);
    SocketAddress *first = &lookup->found[0];
    if (inet_pton(AF_INET, lookup->name, &first->four.sin_addr) == 1) {
        first->four.sin_family = AF_INET;
        first->four.sin_port = lookup->port;
        lookup->count = 1;
    } else if (inet_pton(AF_INET6, lookup->name, &first->six.sin6_addr) == 1) {
        first->six.sin6_family = AF_INET6;
        first->six.sin6_port = lookup->port;
        lookup->count = 1;
    }
    return true;
}

static void look_up(BlockingJob *job) {
    HostLookup *lookup = &((LookupJob *)job)->lookup;
    struct addrinfo hints = {.ai_family = AF_UNSPEC, .ai_socktype = SOCK_STREAM}, *results = NULL;
    if (getaddrinfo(lookup->name, NULL, &hints, &results)) return;
    for (struct addrinfo *entry = results; entry && lookup->count < MOST_ADDRESSES; entry = entry->ai_next) {
        if (entry->ai_family != AF_INET && entry->ai_family != AF_INET6) continue;
        SocketAddress *address = &lookup->found[lookup->count++];
        memcpy(address, entry->ai_addr, entry->ai_addrlen);
        if (entry->ai_family == AF_INET) address->four.sin_port = lookup->port;
        else address->six.sin6_port = lookup->port;
    }
    freeaddrinfo(results);
}

typedef struct { int64_t host, port, due; const char *otherwise; } HostName;

// Returns zero once at least one address is found.
static int64_t find_host(HostLookup *lookup, const HostName *name) {
    if (sal_rt_fiber_is_cancelled()) return SAL_NET_CANCELLED;
    *lookup = (HostLookup){.port = htons((uint16_t)name->port)};
    if (name->port < 0 || name->port > UINT16_MAX || !read_host(lookup, name->host, name->otherwise))
        return SAL_NET_ERROR;
    if (lookup->count) return 0;
    LookupJob *job = malloc(sizeof(*job));
    if (!job) return SAL_NET_ERROR;
    job->job.run = look_up;
    job->lookup = *lookup;
    int64_t status = run_blocking(&job->job, name->due);
    if (!status) *lookup = job->lookup;
    release_job(&job->job);
    return status || lookup->count ? status : SAL_NET_ERROR;
}
