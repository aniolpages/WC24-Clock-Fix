#include "wc24fix/clock.h"
#include "wc24fix/core.h"
#include "wc24fix/network.h"

#include <gccore.h>
#include <ogc/system.h>
#include <stdio.h>
#include <unistd.h>

static void initialize_console(void) {
    GXRModeObj *video_mode;
    void *framebuffer;

    VIDEO_Init();
    video_mode = VIDEO_GetPreferredMode(NULL);
    framebuffer = MEM_K0_TO_K1(SYS_AllocateFramebuffer(video_mode));
    VIDEO_Configure(video_mode);
    VIDEO_SetNextFramebuffer(framebuffer);
    VIDEO_SetBlack(FALSE);
    VIDEO_Flush();
    VIDEO_WaitVSync();
    if (video_mode->viTVMode & VI_NON_INTERLACE) VIDEO_WaitVSync();
    CON_InitEx(video_mode, 20, 20, video_mode->fbWidth - 40,
               video_mode->xfbHeight - 40);
}

static void return_to_loader(void) {
    puts("Returning to the Homebrew Channel in 5 seconds...");
    sleep(5);
}

static int fail(const char *message) {
    printf("FAILED\n%s\n", message);
    return_to_loader();
    return 1;
}

int main(void) {
    wf_prerequisites prerequisites = {0};
    uint64_t utc_seconds = 0;
    size_t i;

    initialize_console();

    puts("WC24 Clock Fix\n");
    printf("Checking connection... ");
    fflush(stdout);
    if (wf_network_initialize() < 0) return fail("Network unavailable.");
    prerequisites.network_initialized = 1;
    if (wf_resolve_service_hosts() < 0) return fail("Service DNS check failed.");
    for (i = 0; i < 3; i++) prerequisites.dns_ok[i] = 1;
    puts("OK");

    printf("Synchronizing WC24 clock... ");
    fflush(stdout);
    if (wf_get_validated_utc(&utc_seconds) < 0)
        return fail("Could not obtain network time.");
    prerequisites.sntp_ok = 1;
    if (wf_clock_preflight(utc_seconds) < 0)
        return fail("Console clock is outside the safe range.");
    prerequisites.rtc_ok = 1;
    prerequisites.clock_safe = 1;
    if (!wf_should_apply_fix(&prerequisites))
        return fail("Safety checks did not pass.");
    if (wf_apply_clock_fix(utc_seconds) < 0)
        return fail("Clock update failed.");
    puts("DONE\n");
    puts("News and Forecast clock data synchronized.");
    return_to_loader();
    return 0;
}
