#include "wc24fix/network.h"

#include "wc24fix/core.h"
#include "wc24fix/dns.h"

#include <errno.h>
#include <malloc.h>
#include <network.h>
#include <ogc/isfs.h>
#include <ogc/lwp_watchdog.h>
#include <stdlib.h>
#include <string.h>

#define DNS_TIMEOUT_SECONDS 2
#define SNTP_TIMEOUT_SECONDS 4
#define MAX_DNS_SERVERS 3
#define NETWORK_CONFIG_SIZE 7004

typedef struct dns_server {
    unsigned char address[4];
} dns_server;

static dns_server resolvers[MAX_DNS_SERVERS];
static size_t resolver_count;
static uint16_t next_transaction_id = 0x5700U;

_Static_assert(sizeof(struct sockaddr_in) == 16, "unexpected Wii sockaddr ABI");

static int same_address(const unsigned char left[4], const unsigned char right[4]) {
    return memcmp(left, right, 4) == 0;
}

static void add_resolver(const unsigned char address[4]) {
    static const unsigned char zero[4] = {0, 0, 0, 0};
    size_t i;
    if (!address || resolver_count >= MAX_DNS_SERVERS || same_address(address, zero)) return;
    for (i = 0; i < resolver_count; i++) {
        if (same_address(resolvers[i].address, address)) return;
    }
    memcpy(resolvers[resolver_count++].address, address, 4);
}

static void load_configured_resolvers(void) {
    unsigned char addresses[3][4];
    unsigned char *config;
    size_t count;
    size_t i;
    s32 fd;
    s32 bytes_read;

    if (ISFS_Initialize() < 0) return;
    config = memalign(32, NETWORK_CONFIG_SIZE);
    if (!config) {
        ISFS_Deinitialize();
        return;
    }
    fd = ISFS_Open("/shared2/sys/net/02/config.dat", ISFS_OPEN_READ);
    if (fd >= 0) {
        bytes_read = ISFS_Read(fd, config, NETWORK_CONFIG_SIZE);
        ISFS_Close(fd);
        if (bytes_read == NETWORK_CONFIG_SIZE) {
            count = wf_wii_net_config_dns_servers(config, NETWORK_CONFIG_SIZE,
                                                  addresses, 3);
            for (i = 0; i < count; i++) add_resolver(addresses[i]);
        }
    }
    free(config);
    ISFS_Deinitialize();
}

static s32 dns_query(const char *host, const dns_server *server,
                     uint16_t transaction_id, unsigned char address[4]) {
    unsigned char query[WF_DNS_PACKET_MAX];
    unsigned char response[WF_DNS_PACKET_MAX];
    size_t query_size;
    struct sockaddr_in target;
    struct sockaddr_in sender;
    socklen_t sender_size = 8;
    struct timeval timeout;
    fd_set reads;
    s32 socket_fd;
    s32 result;

    if (wf_dns_build_query(host, transaction_id, query, sizeof(query), &query_size) < 0)
        return -EINVAL;
    socket_fd = net_socket(AF_INET, SOCK_DGRAM, 0);
    if (socket_fd < 0) return socket_fd;
    wf_build_wii_sockaddr4(server->address, 53,
                           (unsigned char *)&target, sizeof(target));
    result = net_sendto(socket_fd, query, (s32)query_size, 0,
                        (struct sockaddr *)&target, target.sin_len);
    if (result == (s32)query_size) {
        FD_ZERO(&reads);
        FD_SET(socket_fd, &reads);
        timeout.tv_sec = DNS_TIMEOUT_SECONDS;
        timeout.tv_usec = 0;
        result = net_select(socket_fd + 1, &reads, NULL, NULL, &timeout);
        if (result > 0) {
            memset(&sender, 0, sizeof(sender));
            sender.sin_len = 8;
            result = net_recvfrom(socket_fd, response, sizeof(response), 0,
                                  (struct sockaddr *)&sender, &sender_size);
        } else if (result == 0) {
            result = -ETIMEDOUT;
        }
    } else if (result >= 0) {
        result = -EIO;
    }
    if (result > 0) {
        if (sender.sin_port != htons(53) ||
            memcmp(&sender.sin_addr.s_addr, server->address, 4) != 0 ||
            wf_dns_parse_a_response(response, (size_t)result, transaction_id,
                                    host, address) < 0) {
            result = -EIO;
        } else {
            result = 0;
        }
    } else if (result == 0) {
        result = -EIO;
    }
    net_close(socket_fd);
    return result;
}

static s32 resolve_host(const char *host, u32 *address) {
    size_t i;
    s32 result = -ETIMEDOUT;
    for (i = 0; i < resolver_count; i++) {
        unsigned char resolved[4];
        result = dns_query(host, &resolvers[i], ++next_transaction_id, resolved);
        if (result == 0) {
            memcpy(address, resolved, 4);
            return 0;
        }
    }
    return result;
}

int wf_network_initialize(void) {
    static const unsigned char cloudflare[4] = {1, 1, 1, 1};
    static const unsigned char google[4] = {8, 8, 8, 8};
    char local_ip[16] = "";
    char netmask[16] = "";
    char gateway[16] = "";
    s32 result;

    resolver_count = 0;
    result = if_config(local_ip, netmask, gateway, true, 10);
    if (result < 0) return result;
    load_configured_resolvers();
    if (resolver_count == 0) {
        add_resolver(cloudflare);
        add_resolver(google);
    }
    return resolver_count > 0 ? 0 : -EIO;
}

int wf_resolve_service_hosts(void) {
    size_t i;
    for (i = 0; wf_service_host(i); i++) {
        u32 address;
        s32 result = resolve_host(wf_service_host(i), &address);
        if (result < 0) return result;
    }
    return 0;
}

int wf_get_validated_utc(uint64_t *utc_seconds) {
    const char host[] = "time.cloudflare.com";
    unsigned char request[48];
    unsigned char response[48];
    struct sockaddr_in target;
    struct sockaddr_in sender;
    socklen_t sender_size = 8;
    struct timeval timeout;
    fd_set reads;
    uint64_t token;
    u32 address;
    s32 socket_fd;
    s32 result;

    if (!utc_seconds) return -EINVAL;
    *utc_seconds = 0;
    result = resolve_host(host, &address);
    if (result < 0) return result;
    token = ((uint64_t)gettime() << 8) ^ 0x574334436c6f636bULL;
    if (token == 0) token = 1;
    if (wf_sntp_build_request(token, request, sizeof(request)) < 0) return -EINVAL;
    socket_fd = net_socket(AF_INET, SOCK_DGRAM, 0);
    if (socket_fd < 0) return socket_fd;
    wf_build_wii_sockaddr4((const unsigned char *)&address, 123,
                           (unsigned char *)&target, sizeof(target));
    result = net_sendto(socket_fd, request, sizeof(request), 0,
                        (struct sockaddr *)&target, target.sin_len);
    if (result == (s32)sizeof(request)) {
        FD_ZERO(&reads);
        FD_SET(socket_fd, &reads);
        timeout.tv_sec = SNTP_TIMEOUT_SECONDS;
        timeout.tv_usec = 0;
        result = net_select(socket_fd + 1, &reads, NULL, NULL, &timeout);
        if (result > 0) {
            memset(&sender, 0, sizeof(sender));
            sender.sin_len = 8;
            result = net_recvfrom(socket_fd, response, sizeof(response), 0,
                                  (struct sockaddr *)&sender, &sender_size);
        } else if (result == 0) {
            result = -ETIMEDOUT;
        }
    } else if (result >= 0) {
        result = -EIO;
    }
    if (result == (s32)sizeof(response)) {
        if (sender.sin_port != htons(123) || sender.sin_addr.s_addr != address ||
            wf_sntp_parse_response(response, sizeof(response), token, utc_seconds) < 0) {
            result = -EIO;
        } else {
            result = 0;
        }
    } else if (result >= 0) {
        result = -EIO;
    }
    net_close(socket_fd);
    return result;
}
