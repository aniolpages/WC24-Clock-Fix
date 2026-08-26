#include "wc24fix/core.h"

#include <string.h>

static const char *const service_hosts[] = {
    "conntest.nintendowifi.net",
    "news.wiilink.ca",
    "fore.wiilink24.com"
};

const char *wf_service_host(size_t index) {
    return index < sizeof(service_hosts) / sizeof(service_hosts[0]) ?
           service_hosts[index] : NULL;
}

int wf_should_apply_fix(const wf_prerequisites *state) {
    return state && state->network_initialized && state->dns_ok[0] &&
           state->dns_ok[1] && state->dns_ok[2] && state->sntp_ok &&
           state->rtc_ok && state->clock_safe;
}

uint16_t wf_be16(const void *data) {
    const unsigned char *p = data;
    return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}

uint32_t wf_be32(const void *data) {
    const unsigned char *p = data;
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | p[3];
}

uint64_t wf_be64(const void *data) {
    const unsigned char *p = data;
    return ((uint64_t)wf_be32(p) << 32) | wf_be32(p + 4);
}

int wf_decode_kd_time_response(const unsigned char *response, size_t response_size,
                               int32_t *service_result, uint64_t *seconds) {
    if (!response || response_size < 12 || !service_result || !seconds) return -1;
    *service_result = (int32_t)wf_be32(response);
    *seconds = wf_be64(response + 4);
    return 0;
}

static void put_be32(unsigned char *output, uint32_t value) {
    output[0] = (unsigned char)(value >> 24);
    output[1] = (unsigned char)(value >> 16);
    output[2] = (unsigned char)(value >> 8);
    output[3] = (unsigned char)value;
}

static void put_be64(unsigned char *output, uint64_t value) {
    put_be32(output, (uint32_t)(value >> 32));
    put_be32(output + 4, (uint32_t)value);
}

int wf_build_kd_set_utc_request(uint64_t utc_unix_seconds,
                                unsigned char *request, size_t request_size) {
    if (!request || request_size < 12 || utc_unix_seconds < 1577836800ULL ||
        utc_unix_seconds > 2082758399ULL) return -1;
    put_be64(request, utc_unix_seconds);
    put_be32(request + 8, 1);
    return 0;
}

int wf_plan_kd_time_repair(uint64_t utc_unix_seconds, uint32_t hardware_rtc,
                           uint32_t counter_bias,
                           wf_kd_time_repair_plan *plan) {
    uint64_t corrected_rtc;
    if (!plan || utc_unix_seconds < hardware_rtc) return -1;
    corrected_rtc = (uint64_t)hardware_rtc + counter_bias;
    if (corrected_rtc < 631152000ULL || corrected_rtc > 1136073599ULL) return -1;
    plan->rtc_counter = hardware_rtc;
    plan->corrected_rtc = corrected_rtc;
    plan->expected_time_difference = utc_unix_seconds - hardware_rtc;
    return 0;
}

int wf_build_kd_set_rtc_request(uint32_t rtc_counter,
                                unsigned char *request, size_t request_size) {
    if (!request || request_size < 8) return -1;
    put_be32(request, rtc_counter);
    put_be32(request + 4, 1);
    return 0;
}

int wf_sntp_build_request(uint64_t token, unsigned char *packet, size_t packet_size) {
    if (!packet || packet_size < 48 || token == 0) return -1;
    memset(packet, 0, 48);
    packet[0] = 0x23;
    put_be64(packet + 40, token);
    return 0;
}

int wf_sntp_parse_response(const unsigned char *packet, size_t packet_size,
                           uint64_t token, uint64_t *unix_seconds) {
    const uint32_t ntp_epoch_delta = 2208988800U;
    uint32_t transmit_seconds;
    unsigned leap;
    unsigned mode;
    if (!packet || packet_size < 48 || !unix_seconds || token == 0) return -1;
    leap = packet[0] >> 6;
    mode = packet[0] & 7U;
    if (leap == 3 || mode != 4 || packet[1] == 0 || packet[1] > 15) return -1;
    if (wf_be64(packet + 24) != token) return -1;
    transmit_seconds = wf_be32(packet + 40);
    if (transmit_seconds < ntp_epoch_delta) return -1;
    *unix_seconds = (uint64_t)(transmit_seconds - ntp_epoch_delta);
    return 0;
}

int wf_build_wii_sockaddr4(const unsigned char address[4], uint16_t port,
                           unsigned char *output, size_t output_size) {
    if (!address || !output || output_size < 8) return -1;
    memset(output, 0, 8);
    output[0] = 8;
    output[1] = 2;
    output[2] = (unsigned char)(port >> 8);
    output[3] = (unsigned char)port;
    memcpy(output + 4, address, 4);
    return 0;
}
