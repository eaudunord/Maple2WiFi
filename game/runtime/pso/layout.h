#pragma once
// Addresses in the loaded Ver. 2 gameplay image. Only the network library
// and list builder share a constant displacement. Globals vary separately.
#ifdef PSO_PAL
#define NET(a) ((a)-0xcf40u)
#define PPP_RINGS 0x8c4fb0e4u
#define PPP_OPEN 0x8c32c50cu
#define PPP_OVERRIDES 0x8c504760u
#define PPP_ENTRY 0x8c1fdd66u
#define PPP_CRC 0x291dad03u
#define CB_ADDR 0x8c5ba5e8u
#define MAPLE_CTX 0x8c562834u
#define LIVE_TABLE 0x8c5a3058u
#define STATUS_PTR 0x8c03658cu
#define CHECK_PTR 0x8c0365a4u
#define QUERY_PTR 0x8c0357bcu
#define GAME_ENTRY 0x8c340848u
#define QUERY_CRC 0x8d0d5e0eu
#define STATUS_ENTRY 0x8c036544u
#define STATUS_CRC 0x5a8341efu
#define LIST_CRC 0x5c2ab620u
#define PROVIDER_CRC 0x04fb8147u
#define HW_CRC 0x8c111d0eu
#else
#define NET(a) (a)
#define CB_ADDR 0x8c5d1988u
#define MAPLE_CTX 0x8c579bd4u
#define LIVE_TABLE 0x8c5ba3f8u
#define STATUS_PTR 0x8c036458u
#define CHECK_PTR 0x8c036470u
#define QUERY_PTR 0x8c0357c4u
#define GAME_ENTRY 0x8c34d788u
#define QUERY_CRC 0x87bc805eu
#define STATUS_ENTRY 0x8c036410u
#define STATUS_CRC 0x1653ec64u
#define LIST_CRC 0x4bdbf000u
#define PROVIDER_CRC 0xb1b6ddd9u
#define HW_CRC 0xd182c42du
#endif
