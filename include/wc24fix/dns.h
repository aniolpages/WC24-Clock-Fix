#ifndef WC24FIX_DNS_H
#define WC24FIX_DNS_H

#include <stddef.h>
#include <stdint.h>

#define WF_DNS_PACKET_MAX 512

int wf_dns_build_query(const char *host, uint16_t transaction_id,
                       unsigned char *packet, size_t packet_size, size_t *written);
int wf_dns_parse_a_response(const unsigned char *packet, size_t packet_size,
                            uint16_t transaction_id, const char *host,
                            unsigned char address[4]);
size_t wf_wii_net_config_dns_servers(const unsigned char *config, size_t config_size,
                                     unsigned char (*addresses)[4], size_t max_addresses);

#endif
