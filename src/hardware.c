/* SPDX-License-Identifier: MPL-2.0 */
#include "hardware.h"
#include "registers.h"

#include <libraries/pcitags.h>
#define __NOLIBBASE__
#include <proto/pcie.h>

const char* intelFamilyName(enum IntelFamily family)
{
    switch (family) {
        case INTEL_LEGACY:
            return "8254x (PCI)";
        case INTEL_PCIE:
            return "8257x/82583 (PCI Express)";
        case INTEL_PCH:
            return "chipset LAN (82566 to I218)";
        case INTEL_PCH_SPT:
            return "chipset LAN (I219)";
        case INTEL_IGB:
            return "82575 to I211";
        default:
            return "unsupported";
    }
}

BOOL openIntel(struct IntelHardware* nic, struct Library* PCIEBase, struct pci_dev* device)
{
    enum IntelFamily family = intelFamily(device);

    if (!nic || nic->device || !PCIEBase || family == INTEL_NONE || !(pci_read_config_word(4, device) & 2)) {
        return FALSE;
    }

    ULONG address = 0, size = 0, flags = 0;
    struct TagItem tags[] = {
        {PRM_MemoryAddr0, (ULONG)&address}, {PRM_MemorySize0, (ULONG)&size},
        {PRM_MemoryFlags0, (ULONG)&flags}, {TAG_DONE, 0}
    };

    // BAR 0 is the memory-mapped register block on every supported controller.
    if (GetBoardAttrsA(device, tags) != 3 || !address || size < (family == INTEL_IGB ? INTEL_IGB_REGISTER_SPAN : INTEL_REGISTER_SPAN) || (flags & 1)) {
        return FALSE;
    }

    nic->owner.ln_Name = "intelgigabit.device";
    struct TagItem owner[] = {{PRM_BoardOwner, (ULONG)&nic->owner}, {TAG_DONE, 0}};

    if (!SetBoardAttrsA(device, owner)) {
        return FALSE;
    }

    nic->pci = PCIEBase;
    nic->device = device;
    nic->family = family;
    ULONG bus = (ULONG)pci_logic_to_physic_addr((APTR)address, device);

    nic->registers = bus ? ObtainPCIRegion(device, bus, size) : NULL;
    if (!nic->registers) {
        closeIntel(nic);
        return FALSE;
    }

    // Nothing may interrupt until the rings exist.
    pci_outl(0xffffffffUL, nic->registers + INTEL_IMC);

    // Firmware or the controller's own NVM load leaves the station address in receive address 0.
    // TODO: fall back to reading the NVM (EERD) when it is not marked valid.
    ULONG low = pci_inl(nic->registers + INTEL_RAL0);
    ULONG high = pci_inl(nic->registers + INTEL_RAH0);

    if (!(high & INTEL_RAH_VALID) || (low & 1) || !(low | (high & 0xffff))) {
        closeIntel(nic);
        return FALSE;
    }
    for (unsigned i = 0; i < 4; ++i) {
        nic->mac[i] = low >> (8 * i);
    }
    nic->mac[4] = high;
    nic->mac[5] = high >> 8;
    return TRUE;
}

void closeIntel(struct IntelHardware* nic)
{
    if (nic && nic->device) {
        struct Library* PCIEBase = nic->pci;

        if (nic->registers) {
            ReleasePCIRegion(nic->device, nic->registers);
        }

        struct TagItem owner[] = {{PRM_BoardOwner, 0}, {TAG_DONE, 0}};

        SetBoardAttrsA(nic->device, owner);
        nic->device = NULL;
        nic->registers = NULL;
    }
}

BOOL readIntelLink(const struct IntelHardware* nic, struct IntelLink* link)
{
    if (!nic || !nic->registers || !link) {
        return FALSE;
    }

    struct Library* PCIEBase = nic->pci;
    ULONG status = pci_inl(nic->registers + INTEL_STATUS);

    // All ones means the controller has gone away.
    if (status == 0xffffffffUL) {
        return FALSE;
    }

    link->up = !!(status & INTEL_STATUS_LU);
    link->full_duplex = link->up && (status & INTEL_STATUS_FD);
    link->megabits = 0;
    if (link->up) {
        link->megabits = (status & INTEL_STATUS_SPEED_1000) ? 1000 : (status & INTEL_STATUS_SPEED_100) ? 100 : 10;
    }
    return TRUE;
}
