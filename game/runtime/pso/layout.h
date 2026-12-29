#pragma once
// Addresses in the loaded Ver. 2 gameplay image. Only the network library
// and list builder share a constant displacement. Globals vary separately.
#ifdef PSO_PAL
#define COMPLETION_CRC 0x89456c41u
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
#elif defined(PSO_JP)
#define COMPLETION_CRC 0xe579cae6u
#define NET(a) ((a)-0x29c0u)
#define MAPLE(a) ((a)-0x29bcu)
#define PPP_RINGS 0x8c505684u
#define PPP_OPEN 0x8c335684u
#define PPP_OVERRIDES 0x8c50ed00u
#define PPP_ENTRY 0x8c1fd202u
#define PPP_CRC 0xff26d716u
#define CB_ADDR 0x8c5cb408u
#define MAPLE_CTX 0x8c573654u
#define LIVE_TABLE 0x8c5b3e78u
#define STATUS_PTR 0x8c0365d8u
#define CHECK_PTR 0x8c0365f0u
#define QUERY_PTR 0x8c035960u
#define GAME_ENTRY 0x8c34adccu
#define QUERY_CRC 0x885c2483u
#define STATUS_ENTRY 0x8c036590u
#define STATUS_CRC 0x7311f00eu
#define LIST_CRC 0xddf5b2adu
#define PROVIDER_CRC 0xb54d3804u
#define HW_CRC 0xf0eefd72u
#else
#define NET(a) (a)
#define PPP_RINGS 0x8c50bbe4u
#define PPP_OPEN 0x8c337f24u
#define PPP_OVERRIDES 0x8c515260u
#define PPP_ENTRY 0x8c1fe1fau
#define PPP_CRC 0xb7b4b24eu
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
#define COMPLETION_CRC 0x69fcdfa7u
#define PROVIDER_CRC 0xb1b6ddd9u
#define HW_CRC 0xd182c42du
#endif

#ifdef PSO_JP
#define LAUNCH "0x8c013350"
#define CONTINUE_AT "0x8c004028"
#define ENTRY_PC 0x8c013350
#define RESUME_PC 0x8c004028
#define RESUME_PTR 0x8c008500
#define HOOK_PC 0x8c012ebe
#define LITERAL 0x8c0130ac
#define QUERY_START 0x8c0358dc
#else
#define MAPLE(a) NET(a)
#define LAUNCH "0x8c013380"
#define CONTINUE_AT "0x8c008428"
#define ENTRY_PC 0x8c013380
#define RESUME_PC 0x8c008428
#define RESUME_PTR 0x8c008308
#define HOOK_PC 0x8c012eda
#define LITERAL 0x8c0130cc
#define QUERY_START 0x8c035738
#endif
