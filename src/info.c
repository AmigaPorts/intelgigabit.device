/* SPDX-License-Identifier: MPL-2.0 */
#include "hardware.h"

#include <proto/exec.h>
#include <proto/pcie.h>
#include <stdio.h>

struct Library* PCIEBase;

int main(void)
{
    PCIEBase = OpenLibrary("pcie.library", 2);
    if (!PCIEBase) {
        PCIEBase = OpenLibrary("bcmpcie.library", 2);
    }

    if (!PCIEBase) {
        return 20;
    }

    struct pci_dev* device = NULL;
    unsigned found = 0;
    int result = 0;

    while ((device = pci_find_class(INTEL_CLASS_ETHERNET, device))) {
        enum IntelFamily family = intelFamily(device);

        if (device->vendor != INTEL_VENDOR) {
            continue;
        }
        ++found;
        printf("%04x:%04x %s\n", device->vendor, device->device, intelFamilyName(family));
        if (family == INTEL_NONE) {
            continue;
        }

        struct IntelHardware nic = {0};
        struct IntelLink link;

        if (openIntel(&nic, PCIEBase, device) && readIntelLink(&nic, &link)) {
            printf("  MAC %02x:%02x:%02x:%02x:%02x:%02x\n", nic.mac[0], nic.mac[1], nic.mac[2], nic.mac[3], nic.mac[4],
                nic.mac[5]);
            if (link.up) {
                printf("  Link up, %u Mbit/s %s duplex\n", link.megabits, link.full_duplex ? "full" : "half");
            } else {
                puts("  Link down");
            }
        } else {
            puts("  Busy or unusable (in use by intelgigabit.device?)");
            result = 20;
        }
        closeIntel(&nic);
    }
    if (!found) {
        puts("No Intel Ethernet controller found");
        result = 20;
    }

    CloseLibrary(PCIEBase);
    return result;
}
