#include "wc24fix/clock.h"

#include "wc24fix/core.h"

#include <gccore.h>
#include <ogc/conf.h>
#include <ogc/ipc.h>
#include <ogc/system.h>
#include <string.h>

#define KD_GET_UNIVERSAL_TIME 0x14
#define KD_SET_UNIVERSAL_TIME 0x15
#define KD_SET_RTC_COUNTER 0x17
#define MAX_VERIFICATION_DELTA_SECONDS 10

extern u32 __SYS_GetRTC(u32 *gctime);

static int create_repair_plan(uint64_t utc_seconds,
                              wf_kd_time_repair_plan *plan) {
    u32 hardware_rtc = 0;
    u32 counter_bias = 0;
    s32 result;

    if (__SYS_GetRTC(&hardware_rtc) != 1) return -1;
    result = CONF_GetCounterBias(&counter_bias);
    if (result < 0) return result;
    return wf_plan_kd_time_repair(utc_seconds, hardware_rtc,
                                  counter_bias, plan);
}

static int read_universal_time(s32 fd, uint64_t *utc_seconds) {
    unsigned char response[32] ATTRIBUTE_ALIGN(32);
    int32_t service_result = 0;
    s32 ipc_result;

    memset(response, 0, sizeof(response));
    ipc_result = IOS_Ioctl(fd, KD_GET_UNIVERSAL_TIME,
                           NULL, 0, response, 12);
    if (ipc_result < 0) return ipc_result;
    if (wf_decode_kd_time_response(response, 12, &service_result,
                                   utc_seconds) < 0) return -1;
    return service_result;
}

int wf_clock_preflight(uint64_t utc_seconds) {
    wf_kd_time_repair_plan plan;
    return create_repair_plan(utc_seconds, &plan);
}

int wf_apply_clock_fix(uint64_t utc_seconds) {
    unsigned char utc_request[32] ATTRIBUTE_ALIGN(32);
    unsigned char rtc_request[32] ATTRIBUTE_ALIGN(32);
    unsigned char response[32] ATTRIBUTE_ALIGN(32);
    wf_kd_time_repair_plan plan;
    uint64_t verified_utc = 0;
    uint64_t delta;
    int32_t service_result;
    s32 fd;
    s32 result;

    result = create_repair_plan(utc_seconds, &plan);
    if (result < 0) return result;
    memset(utc_request, 0, sizeof(utc_request));
    memset(rtc_request, 0, sizeof(rtc_request));
    if (wf_build_kd_set_utc_request(utc_seconds, utc_request,
                                    sizeof(utc_request)) < 0 ||
        wf_build_kd_set_rtc_request(plan.rtc_counter, rtc_request,
                                    sizeof(rtc_request)) < 0) return -1;

    fd = IOS_Open("/dev/net/kd/time", IPC_OPEN_NONE);
    if (fd < 0) return fd;
    memset(response, 0, sizeof(response));
    result = IOS_Ioctl(fd, KD_SET_UNIVERSAL_TIME,
                       utc_request, 12, response, 4);
    if (result >= 0) {
        service_result = (int32_t)wf_be32(response);
        result = service_result;
    }
    if (result >= 0) {
        memset(response, 0, sizeof(response));
        result = IOS_Ioctl(fd, KD_SET_RTC_COUNTER,
                           rtc_request, 8, response, 4);
        if (result >= 0) {
            service_result = (int32_t)wf_be32(response);
            result = service_result;
        }
    }
    IOS_Close(fd);
    if (result < 0) return result;

    fd = IOS_Open("/dev/net/kd/time", IPC_OPEN_NONE);
    if (fd < 0) return fd;
    result = read_universal_time(fd, &verified_utc);
    IOS_Close(fd);
    if (result < 0) return result;
    delta = verified_utc > utc_seconds ? verified_utc - utc_seconds :
                                         utc_seconds - verified_utc;
    return delta <= MAX_VERIFICATION_DELTA_SECONDS ? 0 : -1;
}
