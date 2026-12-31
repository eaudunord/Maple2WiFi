#pragma once
#include <kos/net.h>
#ifdef __cplusplus
extern "C" {
#endif
// Call only from a normal thread. Lifecycle operations must be serialized.
// Probe opens a short session, verifies an echo and closes it. Returns the grant.
int m2w_kos_probe(unsigned bytes);
// Returns the default interface after DHCP, or NULL. Requires INIT_DEFAULT without INIT_NET.
netif_t *m2w_kos_init(unsigned bytes);
unsigned m2w_kos_grant(void);
// Request a resize on the next poll. Returns 0 if queued, -1 on error.
int m2w_kos_request_size(unsigned bytes);
// Wait for the Pico to acknowledge all queued bytes. Returns 0 or -1.
int m2w_kos_flush(unsigned timeout_ms);
void m2w_kos_shutdown(void);
#ifdef __cplusplus
}
#endif
