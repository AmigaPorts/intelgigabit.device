/* SPDX-License-Identifier: MPL-2.0
 * One ring in each direction on queue 0, with legacy descriptors except for receive
 * on the 82575 and later, which uses the advanced one-buffer format. The sequence follows
 * i219.device's transport, generalised by controller family; family differences
 * were checked against FreeBSD's sys/dev/e1000. See SOURCES.md.
 *
 * Keep the firmware PHY configuration, including on an I219 MAC reset.
 */
#include "transport.h"
#include "registers.h"

#define __NOLIBBASE__
#include <proto/pcie.h>

enum {
    ETHERNET_HEADER = 14,
    ETHERNET_MINIMUM = 60,
    ETHERNET_MAXIMUM = 1518,
    DRAIN_POLLS = 800,
    POLL_MICROS = 100,
};

struct Descriptor {
    ULONG address, address_high, lower, upper;
};

_Static_assert(sizeof(struct Descriptor) == INTEL_DESCRIPTOR_SIZE, "Intel legacy descriptor size");

static ULONG readRegister(struct IntelHardware* nic, ULONG reg)
{
    struct Library* PCIEBase = nic->pci;

    return pci_inl(nic->registers + reg);
}

static void writeRegister(struct IntelHardware* nic, ULONG reg, ULONG value)
{
    struct Library* PCIEBase = nic->pci;

    pci_outl(value, nic->registers + reg);
}

static void modifyRegister(struct IntelHardware* nic, ULONG reg, ULONG clear, ULONG set)
{
    writeRegister(nic, reg, (readRegister(nic, reg) & ~clear) | set);
}

static BOOL isChipset(const struct IntelHardware* nic)
{
    return nic->family == INTEL_PCH || nic->family == INTEL_PCH_SPT;
}

// The statistics registers clear when read. The first call after intelStart() discards what
// accumulated before it.
void intelSampleCounters(struct IntelHardware* nic)
{
    // All ones means the controller has gone away.
    if (!nic->online || readRegister(nic, INTEL_STATUS) == 0xffffffffUL) {
        return;
    }

    struct NicCounters now;

    now.rx_crc_errors = readRegister(nic, INTEL_CRCERRS);
    now.rx_align_errors = readRegister(nic, INTEL_ALGNERRC);
    now.rx_missed = readRegister(nic, INTEL_MPC);
    now.rx_runts = readRegister(nic, INTEL_RUC);
    now.rx_oversize = readRegister(nic, INTEL_ROC);
    now.rx_jabber = readRegister(nic, INTEL_RJC);
    now.rx_pause = readRegister(nic, INTEL_XONRXC) + readRegister(nic, INTEL_XOFFRXC);
    now.tx_pause = readRegister(nic, INTEL_XONTXC) + readRegister(nic, INTEL_XOFFTXC);

    BOOL halfDuplex = !isChipset(nic);

    if (halfDuplex) {
        now.single_collisions = readRegister(nic, INTEL_SCC);
        now.multiple_collisions = readRegister(nic, INTEL_MCC);
        now.late_collisions = readRegister(nic, INTEL_LATECOL);
        now.excess_collisions = readRegister(nic, INTEL_ECOL);
        now.collisions = readRegister(nic, INTEL_COLC);
        now.deferrals = readRegister(nic, INTEL_DC);
    }

    if (!nic->counting) {
        nic->counting = TRUE;
        return;
    }

    nic->count.rx_crc_errors += now.rx_crc_errors;
    nic->count.rx_align_errors += now.rx_align_errors;
    nic->count.rx_missed += now.rx_missed;
    nic->count.rx_runts += now.rx_runts;
    nic->count.rx_oversize += now.rx_oversize;
    nic->count.rx_jabber += now.rx_jabber;
    nic->count.rx_pause += now.rx_pause;
    nic->count.tx_pause += now.tx_pause;
    if (halfDuplex) {
        nic->count.single_collisions += now.single_collisions;
        nic->count.multiple_collisions += now.multiple_collisions;
        nic->count.late_collisions += now.late_collisions;
        nic->count.excess_collisions += now.excess_collisions;
        nic->count.collisions += now.collisions;
        nic->count.deferrals += now.deferrals;
    }
    // The controller drops these itself, so they never reach the receive ring. Jabber is left
    // out: those frames have bad CRCs and would be counted twice.
    nic->count.rx_hardware_bad += now.rx_crc_errors + now.rx_align_errors + now.rx_runts + now.rx_oversize;
}

static volatile struct Descriptor* descriptor(struct IntelHardware* nic, unsigned ring, unsigned index)
{
    return (volatile struct Descriptor*)(nic->dma + ring) + index;
}

static UWORD advance(UWORD index)
{
    return (index + 1) % INTEL_RING_COUNT;
}

static ULONG rxQueue(const struct IntelHardware* nic)
{
    return nic->family == INTEL_IGB ? INTEL_IGB_RX_QUEUE : INTEL_RX_QUEUE;
}

static ULONG txQueue(const struct IntelHardware* nic)
{
    return nic->family == INTEL_IGB ? INTEL_IGB_TX_QUEUE : INTEL_TX_QUEUE;
}

// Hand a receive buffer to the controller. The last two words are clear in both formats:
// status for legacy descriptors, the unused header address for advanced ones.
static void setReceiveDescriptor(struct IntelHardware* nic, unsigned index)
{
    volatile struct Descriptor* rx = descriptor(nic, INTEL_RX_RING, index);

    rx->address = __builtin_bswap32(nic->bus_address + INTEL_RX_BUFFERS + index * INTEL_BUFFER_SIZE);
    rx->address_high = 0;
    rx->lower = 0;
    rx->upper = 0;
}

// Poll until the masked register bits reach the wanted value.
static BOOL waitFor(struct IntelHardware* nic, ULONG reg, ULONG mask, ULONG wanted)
{
    for (unsigned i = 0; i < DRAIN_POLLS; ++i) {
        if ((readRegister(nic, reg) & mask) == wanted) {
            return TRUE;
        }
        nic->delay(nic->context, POLL_MICROS);
    }

    return FALSE;
}

UBYTE* intelTxBuffer(struct IntelHardware* nic, unsigned index)
{
    return nic->dma + INTEL_TX_BUFFERS + index * INTEL_BUFFER_SIZE;
}

BOOL intelSetAddress(struct IntelHardware* nic, const UBYTE address[6])
{
    ULONG low = (ULONG)address[3] << 24 | (ULONG)address[2] << 16 | (ULONG)address[1] << 8 | address[0];
    ULONG high = (ULONG)address[5] << 8 | address[4];

    if (!(low | high) || (low & 1)) {
        return FALSE;
    }

    if (readRegister(nic, INTEL_RAL0) != low || (readRegister(nic, INTEL_RAH0) & 0xffff) != high) {
        writeRegister(nic, INTEL_RAL0, low);
        writeRegister(nic, INTEL_RAH0, high | INTEL_RAH_VALID);
    }
    return TRUE;
}

BOOL intelUpdateLink(struct IntelHardware* nic)
{
    struct IntelLink link;

    if (!readIntelLink(nic, &link)) {
        return FALSE;
    }

    nic->link = link.up;
    nic->speed = (ULONG)link.megabits * 1000000;
    return TRUE;
}

BOOL intelInterrupt(struct IntelHardware* nic)
{
    if (!nic->online) {
        return FALSE;
    }

    ULONG cause = readRegister(nic, INTEL_ICR);

    if (cause == 0xffffffffUL || !(cause & INTEL_INTERRUPTS)) {
        return FALSE;
    }

    ++nic->count.interrupts;

    // Reading does not clear the causes in every interrupt mode, so write them back too.
    writeRegister(nic, INTEL_ICR, cause);
    return TRUE;
}

static BOOL stopEngines(struct IntelHardware* nic)
{
    writeRegister(nic, INTEL_IMC, 0xffffffffUL);
    modifyRegister(nic, INTEL_RCTL, INTEL_RCTL_EN, 0);
    modifyRegister(nic, INTEL_TCTL, INTEL_TCTL_EN, 0);

    if (nic->family == INTEL_IGB) {
        modifyRegister(nic, rxQueue(nic) + INTEL_QUEUE_CONTROL, INTEL_QUEUE_ENABLE, 0);
        modifyRegister(nic, txQueue(nic) + INTEL_QUEUE_CONTROL, INTEL_QUEUE_ENABLE, 0);
        if (!waitFor(nic, rxQueue(nic) + INTEL_QUEUE_CONTROL, INTEL_QUEUE_ENABLE, 0) ||
            !waitFor(nic, txQueue(nic) + INTEL_QUEUE_CONTROL, INTEL_QUEUE_ENABLE, 0)) {
            return FALSE;
        }
    }

    (void)readRegister(nic, INTEL_STATUS);
    // Let frames already being transferred finish.
    nic->delay(nic->context, 10000);

    // The 8254x has no way to report outstanding bus-master requests.
    if (nic->family == INTEL_LEGACY) {
        return TRUE;
    }

    modifyRegister(nic, INTEL_CTRL, 0, INTEL_CTRL_MASTER_DISABLE);
    return waitFor(nic, INTEL_STATUS, INTEL_STATUS_MASTER_ACTIVE, 0);
}

static void releaseMaster(struct IntelHardware* nic)
{
    if (nic->family != INTEL_LEGACY) {
        modifyRegister(nic, INTEL_CTRL, INTEL_CTRL_MASTER_DISABLE, 0);
    }
}

BOOL intelStop(struct IntelHardware* nic)
{
    if (!nic->engines) {
        return TRUE;
    }

    // Collect the counts while the controller is still running.
    intelSampleCounters(nic);

    // Mask before going offline, or a shared interrupt line could be left unclaimed.
    writeRegister(nic, INTEL_IMC, 0xffffffffUL);
    nic->online = FALSE;
    if (!stopEngines(nic)) {
        return FALSE;
    }

    writeRegister(nic, rxQueue(nic) + INTEL_QUEUE_LENGTH, 0);
    writeRegister(nic, txQueue(nic) + INTEL_QUEUE_LENGTH, 0);
    releaseMaster(nic);
    if (nic->family != INTEL_LEGACY) {
        modifyRegister(nic, INTEL_CTRL_EXT, INTEL_CTRL_EXT_DRIVER_LOADED, 0);
    }
    // Put back the controller's own address for the next user.
    intelSetAddress(nic, nic->mac);
    (void)readRegister(nic, INTEL_STATUS);
    nic->engines = FALSE;
    return TRUE;
}

// A warm reboot leaves prefetched I219 receive addresses in the MAC.
// Rewriting RDH alone restarts write-back without discarding those addresses.
// Reset the MAC with both engines stopped, before installing a new DMA ring.
static BOOL resetI219Mac(struct IntelHardware* nic)
{
    struct Library* PCIEBase = nic->pci;

    if (!readRegister(nic, INTEL_RX_QUEUE + INTEL_QUEUE_HEAD) &&
        !readRegister(nic, INTEL_RX_QUEUE + INTEL_QUEUE_TAIL)) {
        return TRUE;
    }

    // Never reset an I219 with an outstanding descriptor flush request.
    if (pci_read_config_word(INTEL_PCI_RING_STATUS, nic->device) & INTEL_FLUSH_REQUIRED) {
        return FALSE;
    }

    if (!waitFor(nic, INTEL_EXTCNF_CTRL, INTEL_SWFLAG, 0)) {
        return FALSE;
    }

    modifyRegister(nic, INTEL_EXTCNF_CTRL, 0, INTEL_SWFLAG);
    if (!waitFor(nic, INTEL_EXTCNF_CTRL, INTEL_SWFLAG, INTEL_SWFLAG)) {
        modifyRegister(nic, INTEL_EXTCNF_CTRL, INTEL_SWFLAG, 0);
        return FALSE;
    }

    // Preserve the firmware's PHY setup. Synchronise PCI config and MAC
    // access on both sides of reset. Do not flush the reset write with MMIO.
    ULONG control = readRegister(nic, INTEL_CTRL) & ~INTEL_CTRL_PHY_RST;
    writeRegister(nic, INTEL_STRAP, pci_read_config_word(0, nic->device));
    writeRegister(nic, INTEL_CTRL, control | INTEL_CTRL_RST);
    nic->delay(nic->context, 20000);
    writeRegister(nic, INTEL_STRAP, pci_read_config_word(0, nic->device));

    if (!waitFor(nic, INTEL_CTRL, INTEL_CTRL_RST, 0)) {
        return FALSE;
    }

    // Start with device interrupts masked after reset.
    writeRegister(nic, INTEL_IMC, 0xffffffffUL);
    (void)readRegister(nic, INTEL_ICR);
    return TRUE;
}

// Stop whatever firmware or an earlier user left running, before bus mastering is allowed.
BOOL intelQuiesce(struct IntelHardware* nic)
{
    if (!stopEngines(nic)) {
        return FALSE;
    }

    if (nic->family == INTEL_PCH_SPT && !resetI219Mac(nic)) {
        return FALSE;
    }

    releaseMaster(nic);
    return TRUE;
}

// Stop the controller on the way into a reset: register accesses only, with no waiting on
// timer.device, so this may run with interrupts disabled.
void intelHalt(struct IntelHardware* nic)
{
    if (!nic->device || !nic->registers) {
        return;
    }

    struct Library* PCIEBase = nic->pci;

    writeRegister(nic, INTEL_IMC, 0xffffffffUL);
    nic->online = FALSE;
    modifyRegister(nic, INTEL_RCTL, INTEL_RCTL_EN, 0);
    modifyRegister(nic, INTEL_TCTL, INTEL_TCTL_EN, 0);
    if (nic->family == INTEL_IGB) {
        modifyRegister(nic, rxQueue(nic) + INTEL_QUEUE_CONTROL, INTEL_QUEUE_ENABLE, 0);
        modifyRegister(nic, txQueue(nic) + INTEL_QUEUE_CONTROL, INTEL_QUEUE_ENABLE, 0);
    }
    if (nic->engines) {
        intelSetAddress(nic, nic->mac);
    }
    (void)readRegister(nic, INTEL_STATUS);

    // With bus mastering off the controller cannot reach memory, whatever else it does.
    pci_write_config_word(4, pci_read_config_word(4, nic->device) & ~4, nic->device);
}

static void setRing(struct IntelHardware* nic, ULONG queue, ULONG offset)
{
    writeRegister(nic, queue + INTEL_QUEUE_BASE_HIGH, 0);
    writeRegister(nic, queue + INTEL_QUEUE_BASE_LOW, nic->bus_address + offset);
    writeRegister(nic, queue + INTEL_QUEUE_LENGTH, INTEL_RING_BYTES);
    writeRegister(nic, queue + INTEL_QUEUE_HEAD, 0);
    writeRegister(nic, queue + INTEL_QUEUE_TAIL, 0);
}

// The chipset controllers keep the link settings the firmware chose.
static void setLinkUp(struct IntelHardware* nic)
{
    if (isChipset(nic)) {
        return;
    }

    ULONG clear = INTEL_CTRL_LRST | INTEL_CTRL_ILOS;

    if (nic->family == INTEL_LEGACY) {
        modifyRegister(nic, INTEL_CTRL, clear, INTEL_CTRL_SLU | INTEL_CTRL_ASDE);
    } else {
        modifyRegister(nic, INTEL_CTRL, clear, INTEL_CTRL_SLU);
    }
}

static BOOL phyAccess(struct IntelHardware* nic, ULONG command, UWORD* data)
{
    writeRegister(nic, INTEL_MDIC, command | (INTEL_MDIC_PHY_ADDRESS << INTEL_MDIC_PHY_SHIFT));
    if (!waitFor(nic, INTEL_MDIC, INTEL_MDIC_READY, INTEL_MDIC_READY)) {
        return FALSE;
    }

    ULONG result = readRegister(nic, INTEL_MDIC);

    *data = result;
    return !(result & INTEL_MDIC_ERROR);
}

// Without a reset nothing else is guaranteed to have started the PHY of a controller that has
// no link yet. Failure is not fatal: fibre and SerDes parts have no PHY to answer here.
static void startNegotiation(struct IntelHardware* nic)
{
    if (isChipset(nic) || (readRegister(nic, INTEL_STATUS) & INTEL_STATUS_LU)) {
        return;
    }

    ULONG reg = (ULONG)INTEL_PHY_CONTROL << INTEL_MDIC_REG_SHIFT;
    UWORD control, ignored;

    if (!phyAccess(nic, reg | INTEL_MDIC_OP_READ, &control)) {
        return;
    }

    control &= ~(INTEL_PHY_CONTROL_POWER_DOWN | INTEL_PHY_CONTROL_ISOLATE);
    control |= INTEL_PHY_CONTROL_AUTONEG | INTEL_PHY_CONTROL_RESTART;
    phyAccess(nic, reg | INTEL_MDIC_OP_WRITE | control, &ignored);
}

static void configureTransmit(struct IntelHardware* nic)
{
    if (nic->family != INTEL_IGB) {
        writeRegister(nic, INTEL_TIPG, INTEL_TIPG_COPPER);
    }

    if (nic->family == INTEL_PCH_SPT) {
        writeRegister(nic, txQueue(nic) + INTEL_QUEUE_CONTROL, INTEL_TXDCTL_PCH);
        // Sunrise Point and later transmit arbitration errata, I218/I219 specification update.
        modifyRegister(nic, INTEL_IOSFPC, 0, INTEL_IOSFPC_RDMTS_HEX);
        modifyRegister(nic, INTEL_TARC0, INTEL_TARC0_CB_MULTIQ_3_REQ, INTEL_TARC0_CB_MULTIQ_2_REQ);
    }

    if (nic->family == INTEL_IGB) {
        modifyRegister(nic, txQueue(nic) + INTEL_QUEUE_CONTROL, 0, INTEL_QUEUE_ENABLE);
    }
}

static ULONG transmitControl(struct IntelHardware* nic)
{
    ULONG control = readRegister(nic, INTEL_TCTL) & ~(INTEL_TCTL_CT_MASK | INTEL_TCTL_COLD_MASK);

    control |= INTEL_TCTL_EN | INTEL_TCTL_PSP | INTEL_TCTL_RTLC | (15UL << INTEL_TCTL_CT_SHIFT) |
        (63UL << INTEL_TCTL_COLD_SHIFT);
    if (nic->family != INTEL_LEGACY && nic->family != INTEL_IGB) {
        control |= INTEL_TCTL_MULR;
    }
    return control;
}

BOOL intelStart(struct IntelHardware* nic, const UBYTE address[6])
{
    if (!nic->dma || !nic->delay || nic->engines) {
        return FALSE;
    }

    nic->engines = TRUE;
    if (!stopEngines(nic)) {
        return FALSE;
    }
    releaseMaster(nic);

    if (nic->family != INTEL_LEGACY) {
        modifyRegister(nic, INTEL_CTRL_EXT, 0, INTEL_CTRL_EXT_DRIVER_LOADED);
    }
    setLinkUp(nic);
    startNegotiation(nic);

    nic->rx_consumer = 0;
    nic->tx_producer = 0;
    nic->tx_consumer = 0;
    nic->rx_fragment = FALSE;
    nic->tx.size = INTEL_RING_COUNT;

    for (unsigned i = 0; i < INTEL_RING_COUNT; ++i) {
        volatile struct Descriptor* tx = descriptor(nic, INTEL_TX_RING, i);

        setReceiveDescriptor(nic, i);
        tx->address = __builtin_bswap32(nic->bus_address + INTEL_TX_BUFFERS + i * INTEL_BUFFER_SIZE);
        tx->address_high = 0;
        tx->lower = 0;
        tx->upper = 0;
    }

    if (!intelSetAddress(nic, address)) {
        return FALSE;
    }

    setRing(nic, rxQueue(nic), INTEL_RX_RING);
    setRing(nic, txQueue(nic), INTEL_TX_RING);

    if (nic->family == INTEL_IGB) {
        // Single-vector mode with 2 KiB receive buffers.
        writeRegister(nic, INTEL_IGB_GPIE, 0);
        writeRegister(nic, rxQueue(nic) + INTEL_QUEUE_SRRCTL, INTEL_SRRCTL_ADVANCED_2K);
        modifyRegister(nic, rxQueue(nic) + INTEL_QUEUE_CONTROL, 0, INTEL_QUEUE_ENABLE);
        if (!waitFor(nic, rxQueue(nic) + INTEL_QUEUE_CONTROL, INTEL_QUEUE_ENABLE, INTEL_QUEUE_ENABLE)) {
            return FALSE;
        }
    } else if (nic->family != INTEL_LEGACY) {
        // Keep the receive descriptors in the legacy format.
        modifyRegister(nic, INTEL_RFCTL, INTEL_RFCTL_EXSTEN, 0);
    }

    configureTransmit(nic);
    if (nic->family == INTEL_IGB &&
        !waitFor(nic, txQueue(nic) + INTEL_QUEUE_CONTROL, INTEL_QUEUE_ENABLE, INTEL_QUEUE_ENABLE)) {
        return FALSE;
    }

    // Accept everything; the SANA-II layer filters addresses for each opener.
    writeRegister(nic, INTEL_RCTL, INTEL_RCTL_EN | INTEL_RCTL_UPE | INTEL_RCTL_MPE | INTEL_RCTL_BAM | INTEL_RCTL_SECRC);
    writeRegister(nic, INTEL_TCTL, transmitControl(nic));
    writeRegister(nic, rxQueue(nic) + INTEL_QUEUE_TAIL, INTEL_RING_COUNT - 1);

    if (!intelUpdateLink(nic)) {
        return FALSE;
    }

    (void)readRegister(nic, INTEL_ICR);
    nic->online = TRUE;
    nic->counting = FALSE;
    intelSampleCounters(nic);
    writeRegister(nic, INTEL_IMS, INTEL_INTERRUPTS);
    return TRUE;
}

BOOL intelTransmit(struct IntelHardware* nic, unsigned length)
{
    UWORD slot = nic->tx_producer;

    if (!nic->online || advance(slot) == nic->tx_consumer || length < ETHERNET_HEADER || length > ETHERNET_MAXIMUM) {
        return FALSE;
    }

    UBYTE* packet = intelTxBuffer(nic, slot);

    for (; length < ETHERNET_MINIMUM; ++length) {
        packet[length] = 0;
    }

    volatile struct Descriptor* tx = descriptor(nic, INTEL_TX_RING, slot);

    tx->upper = 0;
    tx->lower = __builtin_bswap32(INTEL_TXD_EOP_IFCS_RS | length);
    nic->tx_producer = advance(slot);
    writeRegister(nic, txQueue(nic) + INTEL_QUEUE_TAIL, nic->tx_producer);
    return TRUE;
}

unsigned intelTxCompleted(struct IntelHardware* nic)
{
    unsigned count = 0;

    for (UWORD i = nic->tx_consumer; i != nic->tx_producer; i = advance(i)) {
        if (!(__builtin_bswap32(descriptor(nic, INTEL_TX_RING, i)->upper) & INTEL_TXD_DD)) {
            break;
        }
        ++count;
    }

    return count;
}

int intelReceive(struct IntelHardware* nic, UBYTE** packet)
{
    volatile struct Descriptor* rx = descriptor(nic, INTEL_RX_RING, nic->rx_consumer);
    BOOL advanced = nic->family == INTEL_IGB;
    ULONG status = __builtin_bswap32(advanced ? rx->lower : rx->upper);

    if (!(status & INTEL_RXD_DD)) {
        return -1;
    }

    // A frame spread over several buffers is oversized: discard every part of it.
    BOOL fragment = nic->rx_fragment || !(status & INTEL_RXD_EOP);
    BOOL flagged = !!(status & (advanced ? INTEL_RXD_ADVANCED_ERRORS : INTEL_RXD_ERRORS));

    nic->rx_fragment = !(status & INTEL_RXD_EOP);
    unsigned length = __builtin_bswap32(advanced ? rx->upper : rx->lower) & 0xffff;

    *packet = nic->dma + INTEL_RX_BUFFERS + nic->rx_consumer * INTEL_BUFFER_SIZE;
    if (fragment) {
        ++nic->count.rx_fragmented;
        return 0;
    }
    if (flagged) {
        ++nic->count.rx_other_errors;
        return 0;
    }
    if (length < ETHERNET_HEADER || length > ETHERNET_MAXIMUM) {
        ++nic->count.rx_length_errors;
        return 0;
    }
    return length;
}

void intelReleaseReceive(struct IntelHardware* nic)
{
    // The advanced write-back overwrites the buffer address, so rebuild the whole descriptor.
    setReceiveDescriptor(nic, nic->rx_consumer);
    writeRegister(nic, rxQueue(nic) + INTEL_QUEUE_TAIL, nic->rx_consumer);
    nic->rx_consumer = advance(nic->rx_consumer);
}
