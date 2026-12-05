/* SPDX-License-Identifier: MPL-2.0 */
#pragma once

#include <exec/libraries.h>
#include <libraries/openpci.h>

enum {
    INTEL_VENDOR = 0x8086,
    INTEL_CLASS_ETHERNET = 0x020000,
    INTEL_RING_COUNT = 64,
};

// Generations of Intel gigabit controllers that differ in how the driver must treat them.
enum IntelFamily {
    INTEL_NONE,
    INTEL_LEGACY,  // 8254x PCI/PCI-X controllers
    INTEL_PCIE,    // 8257x, 82583 and 80003ES2LAN PCI Express controllers
    INTEL_PCH,     // chipset LAN with a separate PHY: ICH8 to Lynx Point (82566 to I218)
    INTEL_PCH_SPT, // chipset LAN from Sunrise Point onwards (I219)
    INTEL_IGB,     // 82575, 82576, 82580, I350, I354, I210 and I211
};

struct IntelRing {
    UWORD size;
};

// Counted since the unit last came online, for S2_GETSPECIALSTATS.
struct NicCounters {
    // By the driver.
    ULONG interrupts, bad_multicast, tx_dropped;
    ULONG rx_length_errors, rx_fragmented, rx_other_errors, rx_buffer_errors;
    // By the controller; which of these it can supply depends on the family.
    ULONG rx_missed, rx_hardware_bad, rx_crc_errors, rx_align_errors, rx_runts, rx_oversize, rx_jabber;
    ULONG rx_pause, tx_pause;
    // Half-duplex counts, not collected from chipset LAN.
    ULONG single_collisions, multiple_collisions, late_collisions, excess_collisions, collisions, deferrals;
};

struct IntelHardware {
    struct Library* pci;
    struct pci_dev* device;
    struct Node owner;
    UBYTE* registers;
    enum IntelFamily family;
    UBYTE mac[6];
    UBYTE* dma;
    ULONG bus_address;
    ULONG speed;
    BOOL online, engines, link, rx_fragment;
    // Supplied by the unit task before the controller is started or stopped.
    void* context;
    void (*delay)(void* context, ULONG micros);
    struct IntelRing tx;
    struct NicCounters count;
    // Whether the statistics registers have been cleared since the controller started.
    BOOL counting;
    UWORD rx_consumer, tx_producer, tx_consumer;
};

struct IntelLink {
    BOOL up;
    BOOL full_duplex;
    UWORD megabits;
};

enum IntelFamily intelFamily(const struct pci_dev* device);
const char* intelFamilyName(enum IntelFamily family);
BOOL openIntel(struct IntelHardware* nic, struct Library* pci, struct pci_dev* device);
void closeIntel(struct IntelHardware* nic);
BOOL readIntelLink(const struct IntelHardware* nic, struct IntelLink* link);
