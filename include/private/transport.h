/* SPDX-License-Identifier: MPL-2.0 */
#pragma once

#include "hardware.h"
#include <stdint.h>

enum {
    INTEL_BUFFER_SIZE = 2048,
    INTEL_DESCRIPTOR_SIZE = 16,
    INTEL_RING_BYTES = INTEL_DESCRIPTOR_SIZE * INTEL_RING_COUNT,
    INTEL_RX_RING = 0,
    INTEL_TX_RING = INTEL_RING_BYTES,
    INTEL_RX_BUFFERS = 2 * INTEL_RING_BYTES,
    INTEL_TX_BUFFERS = INTEL_RX_BUFFERS + INTEL_RING_COUNT * INTEL_BUFFER_SIZE,
    INTEL_DMA_SIZE = INTEL_TX_BUFFERS + INTEL_RING_COUNT * INTEL_BUFFER_SIZE,
    // The oldest controllers want ring bases on a 4 KiB boundary; newer ones need less.
    INTEL_DMA_ALIGN = 4096
};

BOOL intelSetAddress(struct IntelHardware* nic, const UBYTE address[6]);
BOOL intelQuiesce(struct IntelHardware* nic);
void intelHalt(struct IntelHardware* nic);
BOOL intelStart(struct IntelHardware* nic, const UBYTE address[6]);
BOOL intelStop(struct IntelHardware* nic);
BOOL intelUpdateLink(struct IntelHardware* nic);
BOOL intelInterrupt(struct IntelHardware* nic);
BOOL intelTransmit(struct IntelHardware* nic, unsigned length);
unsigned intelTxCompleted(struct IntelHardware* nic);
// Returns -1 when nothing is pending, 0 for a bad frame, otherwise the frame length. A vanished
// controller is detected by intelUpdateLink().
int intelReceive(struct IntelHardware* nic, UBYTE** packet);
void intelReleaseReceive(struct IntelHardware* nic);
// Add what the controller has counted since the last call to its counters. May wait.
void intelSampleCounters(struct IntelHardware* nic);
UBYTE* intelTxBuffer(struct IntelHardware* nic, unsigned index);
