#ifndef WC24FIX_CORE_H
#define WC24FIX_CORE_H

#include <stddef.h>
#include <stdint.h>

typedef struct wf_kd_time_repair_plan {
    uint32_t rtc_counter;
    uint64_t corrected_rtc;
    uint64_t expected_time_difference;
} wf_kd_time_repair_plan;

typedef struct wf_prerequisites {
    int network_initialized;
    int dns_ok[3];
    int sntp_ok;
    int rtc_ok;
    int clock_safe;
} wf_prerequisites;

const char *wf_service_host(size_t index);
int wf_should_apply_fix(const wf_prerequisites *state);
uint16_t wf_be16(const void *data);
uint32_t wf_be32(const void *data);
uint64_t wf_be64(const void *data);
int wf_decode_kd_time_response(const unsigned char *response, size_t response_size,
                               int32_t *service_result, uint64_t *seconds);
int wf_build_kd_set_utc_request(uint64_t utc_unix_seconds,
                                unsigned char *request, size_t request_size);
int wf_plan_kd_time_repair(uint64_t utc_unix_seconds, uint32_t hardware_rtc,
                           uint32_t counter_bias,
                           wf_kd_time_repair_plan *plan);
int wf_build_kd_set_rtc_request(uint32_t rtc_counter,
                                unsigned char *request, size_t request_size);
int wf_sntp_build_request(uint64_t token, unsigned char *packet, size_t packet_size);
int wf_sntp_parse_response(const unsigned char *packet, size_t packet_size,
                           uint64_t token, uint64_t *unix_seconds);
int wf_build_wii_sockaddr4(const unsigned char address[4], uint16_t port,
                           unsigned char *output, size_t output_size);

#endif
