#define NO_SYS 1
#define LWIP_SOCKET 0
#define LWIP_NETCONN 0
#define LWIP_DHCP 1
#ifdef MAPLE_DIRECT
#define LWIP_DNS 1
#define PPP_SUPPORT 1
#define PPP_SERVER 1
#define PPPOS_SUPPORT 1
#define PPP_IPV6_SUPPORT 0
#define PPP_IPV4_SUPPORT 1
#define MEMP_NUM_PPP_PCB 2
#define MEMP_NUM_PPPOS_INTERFACES 2
#define MEMP_NUM_UDP_PCB 20
#define LWIP_HOOK_FILENAME "direct_hook.h"
#else
#define LWIP_DNS 0
#endif
#define LWIP_TCP 1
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
#define TCP_WND (8*TCP_MSS)
#define TCP_SND_BUF (8*TCP_MSS)
#define MEMP_NUM_TCP_SEG 32
#define PBUF_POOL_SIZE 32
#define LWIP_CHKSUM_ALGORITHM 3
#define LWIP_PROVIDE_ERRNO 1
