/* SPDX-License-Identifier: MPL-2.0
 * S2_GETSPECIALSTATS. A statistic this controller cannot measure is left out, not reported as zero.
 */
#include "device.h"
#include "specialstats.h"

struct Records {
    struct Sana2SpecialStatRecord* next;
    ULONG room, supplied;
};

static void add(struct Records* records, ULONG type, const char* name, ULONG count)
{
    if (records->supplied == records->room) {
        return;
    }

    records->next->Type = type;
    records->next->Count = count;
    records->next->String = (STRPTR)name;
    ++records->next;
    ++records->supplied;
}

void fillSpecialStats(struct IGbUnit* unit, struct Sana2SpecialStatHeader* header)
{
    const struct NicCounters* count = &unit->hardware.count;
    struct Records records = {(void*)(header + 1), header->RecordCountMax, 0};
    // Chipset LAN keeps some of these in its PHY, which this driver does not read.
    BOOL collisions = unit->hardware.family != INTEL_PCH && unit->hardware.family != INTEL_PCH_SPT;

    add(&records, S2SS_ETHERNET_BADMULTICAST, "Bad multicasts", count->bad_multicast);
    if (collisions) {
        add(&records, S2SS_ETHERNET_RETRIES, "Retries", count->collisions);
    }
    add(&records, SS_RX_OVERRUNS, "rx_overruns", count->rx_missed);
    add(&records, SS_RX_LENGTH_ERRORS, "rx_length_errors", count->rx_length_errors);
    add(&records, SS_RX_FRAGMENTED, "rx_fragmented", count->rx_fragmented);
    add(&records, SS_RX_OTHER_ERRORS, "rx_other_errors", count->rx_other_errors);
    add(&records, SS_RX_ORPHAN, "rx_orphan", unit->stats.UnknownTypesReceived);
    add(&records, SS_RX_BUFFER_ERRORS, "rx_buffer_errors", count->rx_buffer_errors);
    add(&records, SS_TX_DROPPED, "tx_dropped", count->tx_dropped);
    add(&records, SS_INTERRUPTS, "irq0_count", count->interrupts);
    add(&records, SS_HW_RX_FCS_ERR, "hw_rx_fcs_err", count->rx_crc_errors);
    add(&records, SS_HW_RX_ALIGN_ERR, "hw_rx_align_err", count->rx_align_errors);
    add(&records, SS_HW_RX_PAUSE, "hw_rx_pause", count->rx_pause);
    add(&records, SS_HW_RX_OVERSIZE, "hw_rx_oversize", count->rx_oversize);
    add(&records, SS_HW_RX_JABBER, "hw_rx_jabber", count->rx_jabber);
    add(&records, SS_HW_RX_RUNT, "hw_rx_runt", count->rx_runts);
    add(&records, SS_HW_TX_PAUSE, "hw_tx_pause", count->tx_pause);
    if (collisions) {
        add(&records, SS_HW_TX_SINGLE_COL, "hw_tx_single_col", count->single_collisions);
        add(&records, SS_HW_TX_MULTI_COL, "hw_tx_multi_col", count->multiple_collisions);
        add(&records, SS_HW_TX_LATE_COL, "hw_tx_late_col", count->late_collisions);
        add(&records, SS_HW_TX_EXCESS_COL, "hw_tx_excess_col", count->excess_collisions);
        add(&records, SS_HW_TX_TOTAL_COL, "hw_tx_total_col", count->collisions);
        add(&records, SS_HW_TX_DEFER, "hw_tx_defer", count->deferrals);
    }

    header->RecordCountSupplied = records.supplied;
}
