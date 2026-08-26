#include "wc24fix/core.h"
#include "wc24fix/dns.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;

#define CHECK(condition, message) do { \
    if (!(condition)) { \
        fprintf(stderr, "FAIL: %s\n", message); \
        failures++; \
    } \
} while (0)

static void test_service_hosts_are_exact_and_bounded(void) {
    CHECK(wf_service_host(0) != NULL &&
          strcmp(wf_service_host(0), "conntest.nintendowifi.net") == 0,
          "service host zero must be Nintendo's connection test");
    CHECK(wf_service_host(1) != NULL &&
          strcmp(wf_service_host(1), "news.wiilink.ca") == 0,
          "service host one must be the WiiLink News service");
    CHECK(wf_service_host(2) != NULL &&
          strcmp(wf_service_host(2), "fore.wiilink24.com") == 0,
          "service host two must be the WiiLink Forecast service");
    CHECK(wf_service_host(3) == NULL,
          "the public service check must contain exactly three hosts");
}

static void test_kd_repair_uses_raw_hardware_rtc(void) {
    wf_kd_time_repair_plan plan;

    CHECK(wf_plan_kd_time_repair(1787759373ULL, 47957U, 841033803U, &plan) == 0,
          "the observed post-battery-removal clock state must be safe");
    CHECK(plan.rtc_counter == 47957U,
          "KD must receive the raw hardware RTC without IPL.CB");
    CHECK(plan.corrected_rtc == 841081760ULL,
          "safety validation must use RTC plus IPL.CB");
    CHECK(plan.expected_time_difference == 1787711416ULL,
          "persistent KD difference must be UTC minus raw RTC");
    CHECK(wf_plan_kd_time_repair(1787759373ULL, 47957U, 0U, &plan) != 0,
          "a corrected RTC before 2020 must be rejected before any write");
    CHECK(wf_plan_kd_time_repair(1787759373ULL, 47957U, 1200000000U, &plan) != 0,
          "a corrected RTC after 2035 must be rejected before any write");
}

static void test_clock_fix_requires_every_prerequisite(void) {
    const wf_prerequisites ready = {1, {1, 1, 1}, 1, 1, 1};
    const wf_prerequisites missing[] = {
        {0, {1, 1, 1}, 1, 1, 1},
        {1, {0, 1, 1}, 1, 1, 1},
        {1, {1, 0, 1}, 1, 1, 1},
        {1, {1, 1, 0}, 1, 1, 1},
        {1, {1, 1, 1}, 0, 1, 1},
        {1, {1, 1, 1}, 1, 0, 1},
        {1, {1, 1, 1}, 1, 1, 0}
    };
    size_t i;

    CHECK(wf_should_apply_fix(&ready) == 1,
          "the clock fix must run after every prerequisite succeeds");
    for (i = 0; i < sizeof(missing) / sizeof(missing[0]); i++) {
        CHECK(wf_should_apply_fix(&missing[i]) == 0,
              "one failed prerequisite must prevent the clock write");
    }
    CHECK(wf_should_apply_fix(NULL) == 0,
          "a missing prerequisite state must prevent the clock write");
}

static void put_be64(unsigned char *output, uint64_t value) {
    size_t i;
    for (i = 0; i < 8; i++) output[i] = (unsigned char)(value >> (56 - i * 8));
}

static void test_sntp_exchange_is_strictly_validated(void) {
    const uint64_t token = 0x1122334455667788ULL;
    const uint32_t expected_unix = 1787754300U;
    const uint32_t ntp_seconds = expected_unix + 2208988800U;
    unsigned char request[48];
    unsigned char response[48];
    uint64_t unix_seconds = 0;

    CHECK(wf_sntp_build_request(token, request, sizeof(request)) == 0,
          "SNTP request creation must succeed for a complete buffer");
    CHECK(request[0] == 0x23 && wf_be64(request + 40) == token,
          "SNTP request must be NTPv4 client mode and carry the transaction token");
    memset(response, 0, sizeof(response));
    response[0] = 0x24;
    response[1] = 2;
    put_be64(response + 24, token);
    response[40] = (unsigned char)(ntp_seconds >> 24);
    response[41] = (unsigned char)(ntp_seconds >> 16);
    response[42] = (unsigned char)(ntp_seconds >> 8);
    response[43] = (unsigned char)ntp_seconds;
    CHECK(wf_sntp_parse_response(response, sizeof(response), token, &unix_seconds) == 0 &&
          unix_seconds == expected_unix,
          "SNTP response must validate and convert to Unix UTC");
    response[31] ^= 1;
    CHECK(wf_sntp_parse_response(response, sizeof(response), token, &unix_seconds) != 0,
          "SNTP response with a different origin token must be rejected");
    response[31] ^= 1;
    response[1] = 0;
    CHECK(wf_sntp_parse_response(response, sizeof(response), token, &unix_seconds) != 0,
          "SNTP kiss-of-death response must be rejected");
}

static void test_dns_query_and_matching_a_response(void) {
    unsigned char query[WF_DNS_PACKET_MAX];
    unsigned char response[WF_DNS_PACKET_MAX];
    unsigned char address[4] = {0, 0, 0, 0};
    size_t query_size = 0;
    size_t response_size;

    CHECK(wf_dns_build_query("news.wiilink.ca", 0x1234, query,
                             sizeof(query), &query_size) == 0,
          "DNS query builder must accept the News hostname");
    memcpy(response, query, query_size);
    response[2] = 0x81;
    response[3] = 0x80;
    response[6] = 0;
    response[7] = 1;
    response_size = query_size;
    response[response_size++] = 0xc0;
    response[response_size++] = 0x0c;
    response[response_size++] = 0;
    response[response_size++] = 1;
    response[response_size++] = 0;
    response[response_size++] = 1;
    response[response_size++] = 0;
    response[response_size++] = 0;
    response[response_size++] = 0;
    response[response_size++] = 60;
    response[response_size++] = 0;
    response[response_size++] = 4;
    response[response_size++] = 203;
    response[response_size++] = 0;
    response[response_size++] = 113;
    response[response_size++] = 9;
    CHECK(wf_dns_parse_a_response(response, response_size, 0x1234,
                                  "news.wiilink.ca", address) == 0,
          "matching DNS A response must be accepted");
    CHECK(address[0] == 203 && address[1] == 0 &&
          address[2] == 113 && address[3] == 9,
          "DNS parser must return the complete IPv4 address");
    CHECK(wf_dns_parse_a_response(response, response_size, 0x9999,
                                  "news.wiilink.ca", address) != 0,
          "DNS response with a different transaction ID must be rejected");
}

static void test_active_wii_connection_exposes_resolvers(void) {
    enum { CONNECTION_SIZE = 2332, SECOND = 8 + CONNECTION_SIZE };
    unsigned char config[8 + 3 * CONNECTION_SIZE];
    unsigned char addresses[3][4];
    size_t count;

    memset(config, 0, sizeof(config));
    config[SECOND] = 0x80;
    config[SECOND + 12] = 192;
    config[SECOND + 13] = 168;
    config[SECOND + 14] = 1;
    config[SECOND + 15] = 1;
    config[SECOND + 16] = 9;
    config[SECOND + 17] = 9;
    config[SECOND + 18] = 9;
    config[SECOND + 19] = 9;
    config[SECOND + 20] = 1;
    config[SECOND + 21] = 1;
    config[SECOND + 22] = 1;
    config[SECOND + 23] = 1;
    count = wf_wii_net_config_dns_servers(config, sizeof(config), addresses, 3);
    CHECK(count == 3, "active Wii connection must expose DNS1, DNS2, and gateway");
    CHECK(addresses[0][0] == 9 && addresses[0][3] == 9,
          "configured primary DNS must remain first");
    CHECK(addresses[1][0] == 1 && addresses[1][3] == 1,
          "configured secondary DNS must remain second");
    CHECK(addresses[2][0] == 192 && addresses[2][3] == 1,
          "configured gateway must remain the final resolver candidate");
}

int main(void) {
    test_service_hosts_are_exact_and_bounded();
    test_kd_repair_uses_raw_hardware_rtc();
    test_clock_fix_requires_every_prerequisite();
    test_sntp_exchange_is_strictly_validated();
    test_dns_query_and_matching_a_response();
    test_active_wii_connection_exposes_resolvers();
    if (failures) return EXIT_FAILURE;
    puts("core tests passed");
    return EXIT_SUCCESS;
}
