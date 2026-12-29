/* SPDX-License-Identifier: MPL-2.0 */
#include "device.h"

#include <libraries/pci_constants.h>
#include <libraries/pcitags.h>

#define __NOLIBBASE__
#include <proto/exec.h>
#include <proto/pcie.h>

static void delayMicros(void* context, ULONG micros)
{
    struct IGbUnit* unit = context;
    struct ExecBase* SysBase = unit->base->exec_base;

    unit->delay_timer->tr_node.io_Command = TR_ADDREQUEST;
    unit->delay_timer->tr_time.tv_secs = micros / 1000000;
    unit->delay_timer->tr_time.tv_micro = micros % 1000000;
    DoIO(&unit->delay_timer->tr_node);
}

static ULONG interruptServer(ULONG irq asm("d0"), struct IGbUnit* unit asm("a1"), struct ExecBase* SysBase asm("a6"))
{
    (void)irq;
    if (!intelInterrupt(&unit->hardware)) {
        return 0;
    }
    Signal(&unit->task, 1UL << unit->irq_signal);
    return 1;
}

void releaseInterrupts(struct IGbUnit* unit)
{
    struct Library* PCIEBase = unit->base->pci_base;

    if (unit->server) {
        RemIntVectorServer(unit->board, 0, &unit->interrupt);
        unit->server = FALSE;
    }

    if (unit->vectors) {
        FreeIntVectors(unit->board);
        unit->vectors = FALSE;
    }
}

BOOL closeHardware(struct IGbUnit* unit)
{
    struct ExecBase* SysBase = unit->base->exec_base;
    struct Library* PCIEBase = unit->base->pci_base;
    struct IntelHardware* nic = &unit->hardware;

    if (!intelStop(nic)) {
        return FALSE;
    }

    releaseInterrupts(unit);

    if (unit->irq_signal >= 0) {
        FreeSignal(unit->irq_signal);
        unit->irq_signal = -1;
    }
    if (nic->device) {
        // intelStop() above has already stopped the controller using its rings.
        closeIntel(nic);
        pci_write_config_word(4, unit->saved_command, unit->board);
    }
    if (unit->allocation) {
        ReleaseDMAMemoryForBoard(unit->board, unit->allocation, INTEL_DMA_SIZE + INTEL_DMA_ALIGN - 1);
        unit->allocation = NULL;
        nic->dma = NULL;
    }
    return TRUE;
}

BOOL openHardware(struct IGbUnit* unit)
{
    struct ExecBase* SysBase = unit->base->exec_base;
    struct Library* PCIEBase = unit->base->pci_base;
    struct IntelHardware* nic = &unit->hardware;

    unit->irq_signal = -1;
    unit->saved_command = pci_read_config_word(4, unit->board);
    if (!openIntel(nic, PCIEBase, unit->board)) {
        return FALSE;
    }

    nic->context = unit;
    nic->delay = delayMicros;
    if (!intelQuiesce(nic)) {
        // It would not stop: at least do not leave it able to write to memory.
        unit->saved_command &= ~4;
        pci_write_config_word(4, unit->saved_command, unit->board);
        return FALSE;
    }
    if (!intelUpdateLink(nic)) {
        return FALSE;
    }
    unit->allocation = AllocateDMAMemoryForBoard(unit->board, INTEL_DMA_SIZE + INTEL_DMA_ALIGN - 1, MEM_NONCACHEABLE);
    if (!unit->allocation) {
        return FALSE;
    }
    ULONG bus = (ULONG)pci_logic_to_physic_addr(unit->allocation, unit->board);
    ULONG adjustment = (0UL - bus) & (INTEL_DMA_ALIGN - 1);
    ULONG last = adjustment + INTEL_DMA_SIZE - 1;

    // The rings and buffers are addressed as one bus-contiguous block.
    if (!bus || bus > ~0UL - last ||
        (ULONG)pci_logic_to_physic_addr(unit->allocation + last, unit->board) != bus + last) {
        return FALSE;
    }
    nic->dma = unit->allocation + adjustment;
    nic->bus_address = bus + adjustment;
    unit->irq_signal = AllocSignal(-1);
    if (unit->irq_signal < 0 || AllocIntVectors(unit->board, 1, 1, PCI_IRQ_MSI | PCI_IRQ_INTX) != 1) {
        return FALSE;
    }
    unit->vectors = TRUE;
    unit->interrupt.is_Node.ln_Type = NT_INTERRUPT;
    unit->interrupt.is_Node.ln_Name = (char*)deviceName;
    unit->interrupt.is_Data = unit;
    unit->interrupt.is_Code = (void*)interruptServer;
    if (AddIntVectorServer(unit->board, 0, &unit->interrupt) != PCIE_OK) {
        return FALSE;
    }
    unit->server = TRUE;
    copyBytes(unit->address, nic->mac, 6);
    return pci_set_master(unit->board);
}
