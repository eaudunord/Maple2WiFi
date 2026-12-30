#define NO_SYS 1
#define LWIP_SOCKET 0
#define LWIP_NETCONN 0
#define LWIP_DHCP 1
#ifdef MAPLE_DIRECT
#define LWIP_DNS 1
#ifdef MAPLE_DCNOW
#define LWIP_ALTCP 1
#define LWIP_ALTCP_TLS 1
#define LWIP_ALTCP_TLS_MBEDTLS 1
#define ALTCP_MBEDTLS_AUTHMODE MBEDTLS_SSL_VERIFY_REQUIRED
#define SNTP_SERVER_DNS 1
#define SNTP_CHECK_RESPONSE 2
void dc_set_time(unsigned seconds);
#define SNTP_SET_SYSTEM_TIME(s) dc_set_time(s)
#endif
#define PPP_SUPPORT 1
#define PPP_SERVER 1
#define PAP_SUPPORT 1
#define VJ_SUPPORT 1
#define PPPOS_SUPPORT 1
// Some console receivers need an opening flag even for back-to-back
// frames. Let lwIP emit it once per frame, never once per Maple chunk.
#define PPP_MAXIDLEFLAG 0
#define PPP_IPV6_SUPPORT 0
#define PPP_IPV4_SUPPORT 1
#define MEMP_NUM_PPP_PCB 2
#define MEMP_NUM_PPPOS_INTERFACES 2
#define MEMP_NUM_UDP_PCB 32
#define LWIP_HOOK_FILENAME "direct_hook.h"
#else
#define LWIP_DNS 0
#endif
#define LWIP_TCP 1
#ifdef M2W_SD_CONFIG
// Permit a new setup listener while previous HTTP clients are in TIME_WAIT.
#define SO_REUSE 1
#endif
#define LWIP_NETIF_HOSTNAME 1
#define LWIP_NETIF_STATUS_CALLBACK 1
#define LWIP_NETIF_LINK_CALLBACK 1
// lwIP pools contain pointers. Keep 64-bit host tests naturally aligned.
#if defined(__SIZEOF_POINTER__) && __SIZEOF_POINTER__ == 8
#define MEM_ALIGNMENT 8
#else
#define MEM_ALIGNMENT 4
#endif
#define MEM_SIZE 32768
#define TCP_MSS 1460
// altcp returns credit after TLS has a complete record. Leave room for
// 16 KiB of content, framing and the delayed window update threshold.
#define TCP_WND (16*TCP_MSS)
// Bound a gap-filling segment plus queued data for Maple stream receivers.
#define TCP_OOSEQ_MAX_BYTES (6*TCP_MSS)
#define TCP_SND_BUF (8*TCP_MSS)
#define MEMP_NUM_TCP_SEG 32
#define PBUF_POOL_SIZE 32
#define LWIP_CHKSUM_ALGORITHM 3
#define LWIP_PROVIDE_ERRNO 1
