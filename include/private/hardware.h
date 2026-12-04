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
