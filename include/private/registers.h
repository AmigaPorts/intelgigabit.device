/* SPDX-License-Identifier: MPL-2.0
 * Register offsets and bits of Intel gigabit controllers, checked against the
 * e1000_regs.h, e1000_defines.h and e1000_82575.h headers of FreeBSD's
 * sys/dev/e1000 (revision 698c3b0ce1e7). All registers are little-endian.
 */
#pragma once

enum {
    INTEL_CTRL = 0x0000,
    INTEL_STATUS = 0x0008,
    INTEL_EERD = 0x0014,
    INTEL_CTRL_EXT = 0x0018,
    INTEL_MDIC = 0x0020,
    INTEL_ICR = 0x00c0,
    INTEL_IMS = 0x00d0,
    INTEL_IMC = 0x00d8,
    INTEL_RCTL = 0x0100,
    INTEL_TCTL = 0x0400,
    INTEL_TIPG = 0x0410,
    INTEL_IOSFPC = 0x0f28,
    INTEL_IGB_GPIE = 0x1514,
    INTEL_TARC0 = 0x3840,
    INTEL_RFCTL = 0x5008,
    INTEL_RAL0 = 0x5400,
    INTEL_RAH0 = 0x5404,
    INTEL_REGISTER_SPAN = 0x5408,

    // Queue 0 register blocks. The 82575 and later moved them; the old offsets alias queue 0
    // on real hardware, but the documented offsets are used so nothing depends on that.
    INTEL_RX_QUEUE = 0x2800,
    INTEL_TX_QUEUE = 0x3800,
    INTEL_IGB_RX_QUEUE = 0xc000,
    INTEL_IGB_TX_QUEUE = 0xe000,

    INTEL_IGB_REGISTER_SPAN = 0xe02c, // through the last transmit queue register used

    // Offsets inside a queue block.
    INTEL_QUEUE_BASE_LOW = 0x00,
    INTEL_QUEUE_BASE_HIGH = 0x04,
    INTEL_QUEUE_LENGTH = 0x08,
    INTEL_QUEUE_SRRCTL = 0x0c, // receive queues of the 82575 and later only
    INTEL_QUEUE_HEAD = 0x10,
    INTEL_QUEUE_TAIL = 0x18,
    INTEL_QUEUE_CONTROL = 0x28,
};

// I219 MAC reset and firmware arbitration.
#define INTEL_STRAP 0x000c
#define INTEL_EXTCNF_CTRL 0x0f00
#define INTEL_SWFLAG (1UL << 5)
#define INTEL_CTRL_RST (1UL << 26)
#define INTEL_CTRL_PHY_RST (1UL << 31)
#define INTEL_PCI_RING_STATUS 0xe4
#define INTEL_FLUSH_REQUIRED (1U << 8)

#define INTEL_CTRL_MASTER_DISABLE (1UL << 2) // PCI Express controllers
#define INTEL_CTRL_LRST (1UL << 3)
#define INTEL_CTRL_ASDE (1UL << 5)
#define INTEL_CTRL_SLU (1UL << 6)
#define INTEL_CTRL_ILOS (1UL << 7)

#define INTEL_STATUS_FD (1UL << 0)
#define INTEL_STATUS_LU (1UL << 1)
#define INTEL_STATUS_SPEED_100 (1UL << 6)
#define INTEL_STATUS_SPEED_1000 (1UL << 7)
#define INTEL_STATUS_MASTER_ACTIVE (1UL << 19) // PCI Express controllers

#define INTEL_CTRL_EXT_DRIVER_LOADED (1UL << 28)

// Interrupt causes: transmit descriptor written, link change, receive ring low, overrun, receive timer.
#define INTEL_INT_TXDW (1UL << 0)
#define INTEL_INT_LSC (1UL << 2)
#define INTEL_INT_RXDMT0 (1UL << 4)
#define INTEL_INT_RXO (1UL << 6)
#define INTEL_INT_RXT0 (1UL << 7)
#define INTEL_INTERRUPTS (INTEL_INT_TXDW | INTEL_INT_LSC | INTEL_INT_RXDMT0 | INTEL_INT_RXO | INTEL_INT_RXT0)

#define INTEL_RCTL_EN (1UL << 1)
#define INTEL_RCTL_UPE (1UL << 3)
#define INTEL_RCTL_MPE (1UL << 4)
#define INTEL_RCTL_BAM (1UL << 15)
// Statistics registers, cleared by reading.
#define INTEL_CRCERRS 0x4000
#define INTEL_ALGNERRC 0x4004
#define INTEL_MPC 0x4010
#define INTEL_SCC 0x4014
#define INTEL_ECOL 0x4018
#define INTEL_MCC 0x401c
#define INTEL_LATECOL 0x4020
#define INTEL_COLC 0x4028
#define INTEL_DC 0x4030
#define INTEL_XONRXC 0x4048
#define INTEL_XONTXC 0x404c
#define INTEL_XOFFRXC 0x4050
#define INTEL_XOFFTXC 0x4054
#define INTEL_RUC 0x40a4
#define INTEL_ROC 0x40ac
#define INTEL_RJC 0x40b0

#define INTEL_RCTL_SECRC (1UL << 26)

#define INTEL_TCTL_EN (1UL << 1)
#define INTEL_TCTL_PSP (1UL << 3)
#define INTEL_TCTL_CT_SHIFT 4
#define INTEL_TCTL_CT_MASK (0xffUL << INTEL_TCTL_CT_SHIFT)
#define INTEL_TCTL_COLD_SHIFT 12
#define INTEL_TCTL_COLD_MASK (0x3ffUL << INTEL_TCTL_COLD_SHIFT)
#define INTEL_TCTL_RTLC (1UL << 24)
#define INTEL_TCTL_MULR (1UL << 28)

#define INTEL_RFCTL_EXSTEN (1UL << 15)
#define INTEL_QUEUE_ENABLE (1UL << 25) // RXDCTL/TXDCTL on the 82575 and later
#define INTEL_RAH_VALID (1UL << 31)

// Inter-packet gap for copper links: IPGT 8, IPGR1 8, IPGR2 6.
#define INTEL_TIPG_COPPER (8UL | (8UL << 10) | (6UL << 20))

// MDI control: PHY register access. Copper PHYs integrated with these controllers answer at address 1.
#define INTEL_MDIC_REG_SHIFT 16
#define INTEL_MDIC_PHY_SHIFT 21
#define INTEL_MDIC_PHY_ADDRESS 1UL
#define INTEL_MDIC_OP_WRITE (1UL << 26)
#define INTEL_MDIC_OP_READ (2UL << 26)
#define INTEL_MDIC_READY (1UL << 28)
#define INTEL_MDIC_ERROR (1UL << 30)

#define INTEL_PHY_CONTROL 0
#define INTEL_PHY_CONTROL_RESTART (1U << 9)
#define INTEL_PHY_CONTROL_ISOLATE (1U << 10)
#define INTEL_PHY_CONTROL_POWER_DOWN (1U << 11)
#define INTEL_PHY_CONTROL_AUTONEG (1U << 12)

#define INTEL_SRRCTL_ADVANCED_2K ((1UL << 25) | 2UL) // advanced one-buffer descriptors, 2 KiB buffers

// Sunrise Point and later chipset controllers.
#define INTEL_TXDCTL_PCH ((1UL << 24) | (1UL << 22) | (1UL << 16) | (1UL << 8) | 31)
#define INTEL_IOSFPC_RDMTS_HEX (1UL << 16)
#define INTEL_TARC0_CB_MULTIQ_3_REQ (3UL << 28)
#define INTEL_TARC0_CB_MULTIQ_2_REQ (2UL << 28)

// Advanced one-buffer receive descriptors (82575 and later) are written back as: packet
// information, hash, status[19:0] with errors[31:20], then length[15:0] and VLAN tag. The
// status DD and EOP bits are the legacy ones.
#define INTEL_RXD_ADVANCED_ERRORS 0x97000000UL

// Legacy descriptors: 64-bit buffer address, then two little-endian longwords.
// Receive: length in lower[15:0]; status in upper[7:0], errors in upper[15:8].
// Transmit: length in lower[15:0], command in lower[31:24]; status in upper[7:0].
#define INTEL_RXD_DD (1UL << 0)
#define INTEL_RXD_EOP (1UL << 1)
#define INTEL_RXD_ERRORS 0x9700UL // CRC, symbol, sequence, carrier extension and receive data errors
#define INTEL_TXD_DD (1UL << 0)
#define INTEL_TXD_EOP_IFCS_RS (0x0bUL << 24)
