#ifndef WC24FIX_NETWORK_H
#define WC24FIX_NETWORK_H

#include <stdint.h>

int wf_network_initialize(void);
int wf_resolve_service_hosts(void);
int wf_get_validated_utc(uint64_t *utc_seconds);

#endif
