/* SPDX-License-Identifier: MPL-2.0
 * S2_GETSPECIALSTATS identifiers. The first three are the standard Ethernet ones from
 * devices/sana2specialstats.h. The rest are the private identifiers and name strings of
 * rondoval's genet.device (genet.device/include/genet/genet_specialstats.h, revision 305d38c,
 * MPL-2.0 OR GPL-2.0+, used under MPL-2.0), taken only where the meaning matches.
 */
#pragma once

#include <devices/sana2.h>
#include <devices/sana2specialstats.h>

#define SPECIAL_ID(n) ((((ULONG)S2WireType_Ethernet) & 0xffffUL) << 16 | (ULONG)(n))

// Counted by the driver, except that missed frames come from the controller.
#define SS_RX_OVERRUNS SPECIAL_ID(0x1000)      // frames the controller had no room for
#define SS_RX_LENGTH_ERRORS SPECIAL_ID(0x1004) // impossible or oversized length
#define SS_RX_FRAGMENTED SPECIAL_ID(0x1005)    // a frame spread over several buffers
#define SS_RX_OTHER_ERRORS SPECIAL_ID(0x1006)  // flagged bad, cause not broken down
#define SS_RX_ORPHAN SPECIAL_ID(0x1007)        // no read request for the packet type
#define SS_RX_BUFFER_ERRORS SPECIAL_ID(0x1008) // the opener's copy function failed
#define SS_TX_DROPPED SPECIAL_ID(0x1010)       // a write refused before reaching the wire
#define SS_INTERRUPTS SPECIAL_ID(0x1014)

// Counted by the controller.
#define SS_HW_RX_ALIGN_ERR SPECIAL_ID(0x1106)
#define SS_HW_RX_PAUSE SPECIAL_ID(0x1107)
#define SS_HW_RX_OVERSIZE SPECIAL_ID(0x1108)
#define SS_HW_RX_JABBER SPECIAL_ID(0x1109)
#define SS_HW_RX_RUNT SPECIAL_ID(0x110b)
#define SS_HW_RX_FCS_ERR SPECIAL_ID(0x1105)
#define SS_HW_TX_PAUSE SPECIAL_ID(0x1146)
#define SS_HW_TX_SINGLE_COL SPECIAL_ID(0x1147)
#define SS_HW_TX_MULTI_COL SPECIAL_ID(0x1148)
#define SS_HW_TX_LATE_COL SPECIAL_ID(0x1149)
#define SS_HW_TX_EXCESS_COL SPECIAL_ID(0x114a)
#define SS_HW_TX_TOTAL_COL SPECIAL_ID(0x114b)
#define SS_HW_TX_DEFER SPECIAL_ID(0x114c)
