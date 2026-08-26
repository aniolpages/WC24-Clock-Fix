#ifndef WC24FIX_CLOCK_H
#define WC24FIX_CLOCK_H

#include <stdint.h>

int wf_clock_preflight(uint64_t utc_seconds);
int wf_apply_clock_fix(uint64_t utc_seconds);

#endif
