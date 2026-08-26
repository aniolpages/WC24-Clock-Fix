#include "wc24fix/dns.h"

#include <ctype.h>
#include <string.h>

static uint16_t read_be16(const unsigned char *p) {
    return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}

static int skip_name(const unsigned char *packet, size_t size, size_t *offset) {
    size_t cursor = *offset;
    while (cursor < size) {
        unsigned length = packet[cursor++];
        if (length == 0) {
            *offset = cursor;
            return 0;
        }
        if ((length & 0xc0U) == 0xc0U) {
            if (cursor >= size) return -1;
            *offset = cursor + 1;
            return 0;
        }
        if ((length & 0xc0U) != 0 || length > 63 || cursor + length > size) return -1;
        cursor += length;
    }
    return -1;
}

static int question_matches(const unsigned char *packet, size_t size, size_t *offset,
                            const char *host) {
    size_t cursor = *offset;
    const char *expected = host;
    while (cursor < size) {
        unsigned length = packet[cursor++];
        unsigned i;
        if (length == 0) {
            if (*expected != '\0') return -1;
            *offset = cursor;
            return 0;
        }
        if (length > 63 || cursor + length > size) return -1;
        for (i = 0; i < length; i++) {
            if (!expected[i] ||
                tolower((unsigned char)expected[i]) != tolower(packet[cursor + i])) return -1;
        }
        expected += length;
        cursor += length;
        if (*expected == '.') expected++;
        else if (*expected != '\0') return -1;
    }
    return -1;
}

int wf_dns_build_query(const char *host, uint16_t transaction_id,
                       unsigned char *packet, size_t packet_size, size_t *written) {
    const char *label;
    const char *cursor;
    size_t offset = 12;
    if (written) *written = 0;
    if (!host || !*host || !packet || !written || packet_size < 17) return -1;
    memset(packet, 0, packet_size);
    packet[0] = (unsigned char)(transaction_id >> 8);
    packet[1] = (unsigned char)transaction_id;
    packet[2] = 0x01;
    packet[5] = 0x01;
    label = host;
    cursor = host;
    for (;;) {
        size_t length;
        while (*cursor && *cursor != '.') cursor++;
        length = (size_t)(cursor - label);
        if (length == 0 || length > 63 || label[0] == '-' || label[length - 1] == '-') return -1;
        if (offset + 1 + length + 5 > packet_size) return -1;
        packet[offset++] = (unsigned char)length;
        while (label < cursor) {
            unsigned char c = (unsigned char)*label++;
            if (!(isalnum(c) || c == '-')) return -1;
            packet[offset++] = (unsigned char)tolower(c);
        }
        if (!*cursor) break;
        label = ++cursor;
    }
    packet[offset++] = 0;
    packet[offset++] = 0;
    packet[offset++] = 1;
    packet[offset++] = 0;
    packet[offset++] = 1;
    *written = offset;
    return 0;
}

int wf_dns_parse_a_response(const unsigned char *packet, size_t packet_size,
                            uint16_t transaction_id, const char *host,
                            unsigned char address[4]) {
    size_t offset = 12;
    unsigned questions;
    unsigned answers;
    unsigned i;
    if (!packet || !host || !address || packet_size < 12 ||
        read_be16(packet) != transaction_id) return -1;
    if ((packet[2] & 0x80U) == 0 || (packet[3] & 0x0fU) != 0) return -1;
    questions = read_be16(packet + 4);
    answers = read_be16(packet + 6);
    if (questions != 1) return -1;
    if (question_matches(packet, packet_size, &offset, host) < 0 ||
        offset + 4 > packet_size || read_be16(packet + offset) != 1 ||
        read_be16(packet + offset + 2) != 1) return -1;
    offset += 4;
    for (i = 0; i < answers; i++) {
        unsigned type;
        unsigned class_id;
        unsigned data_length;
        if (skip_name(packet, packet_size, &offset) < 0 || offset + 10 > packet_size) return -1;
        type = read_be16(packet + offset);
        class_id = read_be16(packet + offset + 2);
        data_length = read_be16(packet + offset + 8);
        offset += 10;
        if (offset + data_length > packet_size) return -1;
        if (type == 1 && class_id == 1 && data_length == 4) {
            memcpy(address, packet + offset, 4);
            return 0;
        }
        offset += data_length;
    }
    return -1;
}

size_t wf_wii_net_config_dns_servers(const unsigned char *config, size_t config_size,
                                     unsigned char (*addresses)[4], size_t max_addresses) {
    enum { HEADER_SIZE = 8, CONNECTION_SIZE = 2332, CONNECTION_COUNT = 3 };
    size_t i;
    if (!config || !addresses || max_addresses == 0 ||
        config_size < HEADER_SIZE + CONNECTION_COUNT * CONNECTION_SIZE) return 0;
    for (i = 0; i < CONNECTION_COUNT; i++) {
        const unsigned char *connection = config + HEADER_SIZE + i * CONNECTION_SIZE;
        if ((connection[0] & 0x80U) == 0) continue;
        if (max_addresses > 0) memcpy(addresses[0], connection + 16, 4);
        if (max_addresses > 1) memcpy(addresses[1], connection + 20, 4);
        if (max_addresses > 2) memcpy(addresses[2], connection + 12, 4);
        return max_addresses < 3 ? max_addresses : 3;
    }
    return 0;
}
