/* SPDX-License-Identifier: MPL-2.0 */
#pragma once

#include <exec/execbase.h>
#include <exec/devices.h>
#include <exec/memory.h>
#include <exec/semaphores.h>
#include <exec/interrupts.h>
#include <devices/sana2.h>
#include <devices/timer.h>
#include <utility/hooks.h>
#include <dos/dos.h>
#include <stddef.h>
#include <libraries/openpci.h>
#include "transport.h"

struct IGbBase;
typedef BOOL (*BufferCopy)(APTR destination asm("a0"), APTR source asm("a1"), ULONG length asm("d0"));
struct IGbOpener {
    struct Node node;
    BufferCopy receive, transmit;
    struct Hook* filter;
    ULONG flags;
    struct List types, multicast;
};

struct IGbType {
    struct Node node;
    ULONG type;
    struct Sana2PacketTypeStats stats;
};

struct IGbMulticast {
    struct Node node;
    UBYTE first[6], last[6];
    ULONG references;
};

struct IGbUnit {
    struct Unit unit;
    struct Node node;
    struct IGbBase* base;
    struct pci_dev* board;
    struct IntelHardware hardware;
    struct Task task;
    UBYTE stack[16384];
    struct SignalSemaphore semaphore;
    struct Task* caller;
    ULONG ready_signal, number;
    struct MsgPort* queue;
    struct MsgPort* timer_port;
    struct timerequest* timer;
    // Separate port, so waiting for a delay cannot swallow the tick's signal.
    struct MsgPort* delay_port;
    struct timerequest* delay_timer;
    struct Interrupt interrupt;
    BYTE irq_signal;
    UWORD saved_command;
    UBYTE* allocation;
    BOOL ready, running, vectors, server, configured, exclusive, quit, failed;
    UBYTE address[6];
    struct List openers, reads, writes, events, orphans;
    struct IOSana2Req* active;
    BOOL aborted;
    struct IOSana2Req* transmit[INTEL_RING_COUNT];
    ULONG transmit_age;
    struct Sana2DeviceStats stats;
};

struct IGbBase {
    struct Device device;
    struct ExecBase* exec_base;
    struct Library* pci_base;
    struct Library* utility_base;
    BPTR seglist;
    struct SignalSemaphore semaphore;
    struct List units;
    UWORD* reset_stub;
    APTR old_cold_reboot;
};

extern const char deviceName[];
BOOL installResetHook(struct IGbBase* base);
BOOL removeResetHook(struct IGbBase* base);
void unitTask(void);
BOOL openHardware(struct IGbUnit* unit);
void releaseInterrupts(struct IGbUnit* unit);
BOOL closeHardware(struct IGbUnit* unit);
BOOL performIO(struct IGbUnit* unit, struct IOSana2Req* request);
void receivePackets(struct IGbUnit* unit);
void transmitPackets(struct IGbUnit* unit);
void reportEvents(struct IGbUnit* unit, ULONG events);
enum {
    FLUSH_DATA = 1,   // pending reads, orphan reads, writes and in-flight transmits
    FLUSH_EVENTS = 2, // pending S2_ONEVENT requests
    FLUSH_QUEUED = 4, // requests not yet taken from the unit's message port
    FLUSH_ALL = FLUSH_DATA | FLUSH_EVENTS | FLUSH_QUEUED
};

void flushRequests(struct IGbUnit* unit, struct IGbOpener* opener, ULONG which, BYTE error, ULONG wire);
void fillSpecialStats(struct IGbUnit* unit, struct Sana2SpecialStatHeader* header);
void beginIO(struct IOSana2Req* request asm("a1"), struct IGbBase* base asm("a6"));
LONG abortIO(struct IOSana2Req* request asm("a1"), struct IGbBase* base asm("a6"));
void replyRequest(struct IGbUnit* unit, struct IOSana2Req* request, BYTE error, ULONG wire);
static inline void initializeList(struct List* list)
{
    list->lh_Head = (void*)&list->lh_Tail;
    list->lh_Tail = NULL;
    list->lh_TailPred = (void*)&list->lh_Head;
}

static inline void copyBytes(void* destination, const void* source, unsigned length)
{
    UBYTE* out = destination;
    const UBYTE* in = source;

    while (length--) {
        *out++ = *in++;
    }
}
