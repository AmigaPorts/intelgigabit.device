/* SPDX-License-Identifier: MPL-2.0
 * SanaStress: exercise a SANA-II Ethernet device against QEMU's user-mode network.
 *
 *   SanaStress <device> <count>   ping the gateway <count> times with frames of up to 1514
 *                                 bytes, checking every reply, with S2_OFFLINE/S2_ONLINE every
 *                                 150 pings; then check that pending reads complete in order
 *   SanaStress <device> reboot    go online, ping once and call ColdReboot() with the device
 *                                 still open
 *   SanaStress <device> unload    expunge the closed device and show the ColdReboot() vector
 */
#include <exec/execbase.h>
#include <exec/types.h>
#include <exec/io.h>
#include <exec/memory.h>
#include <devices/sana2.h>
#include <devices/sana2specialstats.h>
#include <devices/timer.h>
#include <dos/dos.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static BOOL copy(APTR to asm("a0"), APTR from asm("a1"), ULONG n asm("d0"))
{
    memcpy(to, from, n);
    return TRUE;
}
static struct TagItem tags[] = {{S2_CopyToBuff, (ULONG)copy}, {S2_CopyFromBuff, (ULONG)copy}, {TAG_DONE, 0}};
static struct MsgPort *rport, *wport, *tport;
static struct IOSana2Req *rd, *wr;
static struct timerequest* tr;
static UBYTE out[1500], in[1600], extra[1600];
static const UBYTE myip[4] = {10, 0, 2, 15}, gwip[4] = {10, 0, 2, 2};
static UBYTE mac[6], gw[6];

static UWORD checksum(const UBYTE* p, int n)
{
    ULONG s = 0;
    for (int i = 0; i + 1 < n; i += 2) s += (p[i] << 8) | p[i + 1];
    if (n & 1) s += p[n - 1] << 8;
    while (s >> 16) s = (s & 0xffff) + (s >> 16);
    return ~s;
}
static int command(UWORD cmd)
{
    wr->ios2_Req.io_Command = cmd;
    DoIO((struct IORequest*)wr);
    return wr->ios2_Req.io_Error;
}
static void postRead(ULONG type)
{
    rd->ios2_Req.io_Command = CMD_READ;
    rd->ios2_Req.io_Flags = 0;
    rd->ios2_PacketType = type;
    rd->ios2_Data = in;
    SendIO((struct IORequest*)rd);
}
static BOOL waitRead(ULONG secs)
{
    tr->tr_node.io_Command = TR_ADDREQUEST;
    tr->tr_time.tv_secs = secs;
    tr->tr_time.tv_micro = 0;
    SendIO(&tr->tr_node);
    while (!CheckIO((struct IORequest*)rd) && !CheckIO(&tr->tr_node))
        Wait((1UL << rport->mp_SigBit) | (1UL << tport->mp_SigBit));
    BOOL got = CheckIO((struct IORequest*)rd) != NULL;
    if (!got) AbortIO((struct IORequest*)rd);
    WaitIO((struct IORequest*)rd);
    if (!CheckIO(&tr->tr_node)) AbortIO(&tr->tr_node);
    WaitIO(&tr->tr_node);
    return got && !rd->ios2_Req.io_Error;
}
static int transmit(const UBYTE* dst, ULONG type, ULONG len)
{
    wr->ios2_Req.io_Flags = 0;
    memcpy(wr->ios2_DstAddr, dst, 6);
    wr->ios2_PacketType = type;
    wr->ios2_DataLength = len;
    wr->ios2_Data = out;
    return command(CMD_WRITE);
}
static BOOL resolve(void)
{
    static const UBYTE all[6] = {255, 255, 255, 255, 255, 255};
    static const UBYTE head[8] = {0, 1, 8, 0, 6, 4, 0, 1};
    memset(out, 0, 28);
    memcpy(out, head, 8);
    memcpy(out + 8, mac, 6);
    memcpy(out + 14, myip, 4);
    memcpy(out + 24, gwip, 4);
    postRead(0x0806);
    if (transmit(all, 0x0806, 28)) return FALSE;
    if (!waitRead(5) || in[7] != 2) return FALSE;
    memcpy(gw, in + 8, 6);
    return TRUE;
}
static long ticksNow(void)
{
    struct DateStamp d;
    DateStamp(&d);
    return d.ds_Days * 4320000 + d.ds_Minute * 3000 + d.ds_Tick;
}
static BOOL ping(unsigned seq, unsigned payload)
{
    unsigned total = 28 + payload;
    memset(out, 0, 28);
    out[0] = 0x45; out[2] = total >> 8; out[3] = total; out[8] = 64; out[9] = 1;
    memcpy(out + 12, myip, 4);
    memcpy(out + 16, gwip, 4);
    UWORD c = checksum(out, 20);
    out[10] = c >> 8; out[11] = c;
    out[20] = 8; out[24] = 0x12; out[25] = 0x34; out[26] = seq >> 8; out[27] = seq;
    for (unsigned i = 0; i < payload; ++i) out[28 + i] = i * 7 + seq;
    c = checksum(out + 20, 8 + payload);
    out[22] = c >> 8; out[23] = c;
    postRead(0x0800);
    if (transmit(gw, 0x0800, total)) { AbortIO((struct IORequest*)rd); WaitIO((struct IORequest*)rd); return FALSE; }
    if (!waitRead(3)) return FALSE;
    return rd->ios2_DataLength >= total && in[9] == 1 && in[20] == 0 && in[26] == (UBYTE)(seq >> 8) &&
        in[27] == (UBYTE)seq && !memcmp(in + 28, out + 28, payload);
}
// Two reads of one type with a read of another queued between them must complete in order.
static BOOL ordering(void)
{
    static const UBYTE all[6] = {255, 255, 255, 255, 255, 255};
    struct MsgPort* port = CreateMsgPort();
    struct IOSana2Req* second = (void*)CreateIORequest(port, sizeof(*second));
    struct IOSana2Req* third = (void*)CreateIORequest(port, sizeof(*third));
    static UBYTE otherData[1600];
    BOOL ok = FALSE;

    if (!second || !third) return FALSE;
    postRead(0x0806);
    struct Message m = second->ios2_Req.io_Message;
    *second = *rd;
    second->ios2_Req.io_Message = m;
    second->ios2_PacketType = 0x0800;
    second->ios2_Data = otherData;
    SendIO((struct IORequest*)second);
    m = third->ios2_Req.io_Message;
    *third = *rd;
    third->ios2_Req.io_Message = m;
    third->ios2_Data = extra;
    SendIO((struct IORequest*)third);

    // An IP frame first: it takes the read in the middle of the queue.
    memset(out, 0, 28 + 18);
    out[0] = 0x45; out[3] = 46; out[8] = 64; out[9] = 1;
    memcpy(out + 12, myip, 4);
    memcpy(out + 16, gwip, 4);
    UWORD c = checksum(out, 20);
    out[10] = c >> 8; out[11] = c;
    out[20] = 8;
    c = checksum(out + 20, 26);
    out[22] = c >> 8; out[23] = c;
    transmit(gw, 0x0800, 46);
    Delay(50);

    // Then one ARP reply, which belongs to the oldest ARP read.
    static const UBYTE head[8] = {0, 1, 8, 0, 6, 4, 0, 1};
    memset(out, 0, 28);
    memcpy(out, head, 8);
    memcpy(out + 8, mac, 6);
    memcpy(out + 14, myip, 4);
    memcpy(out + 24, gwip, 4);
    transmit(all, 0x0806, 28);
    Delay(50);
    ok = CheckIO((struct IORequest*)second) && CheckIO((struct IORequest*)rd) && !CheckIO((struct IORequest*)third);

    AbortIO((struct IORequest*)rd);
    WaitIO((struct IORequest*)rd);
    AbortIO((struct IORequest*)second);
    WaitIO((struct IORequest*)second);
    AbortIO((struct IORequest*)third);
    WaitIO((struct IORequest*)third);
    DeleteIORequest((struct IORequest*)second);
    DeleteIORequest((struct IORequest*)third);
    DeleteMsgPort(port);
    return ok;
}

// The address the ColdReboot() jump table entry currently points to.
static ULONG rebootVector(void)
{
    return *(volatile ULONG*)((UBYTE*)SysBase - 726 + 2);
}

static void specialStats(ULONG room)
{
    static struct {
        struct Sana2SpecialStatHeader header;
        struct Sana2SpecialStatRecord records[40];
    } special;

    special.header.RecordCountMax = room;
    special.header.RecordCountSupplied = 0;
    wr->ios2_StatData = &special;
    if (command(S2_GETSPECIALSTATS)) {
        printf("special statistics error %d\n", wr->ios2_Req.io_Error);
        return;
    }
    printf("special statistics: %lu of room for %lu\n", special.header.RecordCountSupplied, room);
    for (ULONG i = 0; i < special.header.RecordCountSupplied && i < 40; ++i) {
        printf("  %08lx %-18s %lu\n", special.records[i].Type, special.records[i].String, special.records[i].Count);
    }
}

static int unload(const char* name)
{
    ULONG before = rebootVector();
    struct Node* device;

    Forbid();
    device = FindName(&SysBase->DeviceList, (STRPTR)name);
    if (device) RemDevice((struct Device*)device);
    BOOL still = FindName(&SysBase->DeviceList, (STRPTR)name) != NULL;
    Permit();
    printf("%s: %s, ColdReboot %08lx -> %08lx\n", name,
        !device ? "not loaded" : still ? "STILL LOADED" : "expunged", before, rebootVector());
    return still;
}

int main(int argc, char** argv)
{
    if (argc < 3) return 20;
    if (!strcmp(argv[2], "unload")) return unload(argv[1]) ? 10 : 0;
    unsigned count = atoi(argv[2]);
    rport = CreateMsgPort(); wport = CreateMsgPort(); tport = CreateMsgPort();
    rd = (void*)CreateIORequest(rport, sizeof(*rd));
    wr = (void*)CreateIORequest(wport, sizeof(*wr));
    tr = (void*)CreateIORequest(tport, sizeof(*tr));
    if (OpenDevice(TIMERNAME, UNIT_VBLANK, &tr->tr_node, 0)) return 20;
    wr->ios2_BufferManagement = tags;
    if (OpenDevice((STRPTR)argv[1], 0, (struct IORequest*)wr, 0)) { puts("open failed"); return 20; }
    struct Message m = rd->ios2_Req.io_Message;
    *rd = *wr;
    rd->ios2_Req.io_Message = m;
    command(S2_GETSTATIONADDRESS);
    memcpy(mac, wr->ios2_DstAddr, 6);
    memcpy(wr->ios2_SrcAddr, mac, 6);
    if (command(S2_CONFIGINTERFACE)) printf("config error %d\n", wr->ios2_Req.io_Error);
    Delay(100);
    if (!resolve()) { puts("FAIL: no ARP reply"); goto done; }
    if (!strcmp(argv[2], "reboot")) {
        printf("ping before reboot %s\n", ping(0, 100) ? "ok" : "failed");
        postRead(0x0800);
        fflush(stdout);
        Delay(150);
        ColdReboot();
    }
    unsigned good = 0, bad = 0, cycles = 0, slow = 0;
    static const unsigned sizes[] = {1, 18, 100, 511, 1000, 1472};
    struct DateStamp a, b;
    DateStamp(&a);
    for (unsigned i = 0; i < count && bad < 5; ++i) {
        if (i && !(i % 150)) {
            if (command(S2_OFFLINE)) printf("offline error %d\n", wr->ios2_Req.io_Error);
            if (command(S2_ONLINE)) printf("online error %d\n", wr->ios2_Req.io_Error);
            Delay(100);
            if (!resolve()) { puts("FAIL: no ARP reply after online"); break; }
            ++cycles;
        }
        long before = ticksNow();
        BOOL answered = ping(i, sizes[i % 6]);
        long took = ticksNow() - before;
        if (took > 10 && ++slow <= 6) printf("ping %u (%u bytes) took %ld ticks\n", i, sizes[i % 6], took);
        if (answered) ++good;
        else { ++bad; printf("ping %u (%u bytes) failed\n", i, sizes[i % 6]); }
    }
    DateStamp(&b);
    long ticks = (b.ds_Days - a.ds_Days) * 4320000 + (b.ds_Minute - a.ds_Minute) * 3000 + b.ds_Tick - a.ds_Tick;
    printf("pings slower than 0.2 s: %u\n", slow);
    printf("pings ok %u of %u, failed %u, offline/online cycles %u, %ld.%02ld s\n", good, count, bad, cycles,
        ticks / 50, ticks % 50 * 2);
    printf("read ordering %s\n", ordering() ? "ok" : "FAILED");
    static struct Sana2DeviceStats st;
    wr->ios2_StatData = &st;
    command(S2_GETGLOBALSTATS);
    printf("stats: received %lu sent %lu bad %lu unknown %lu\n", st.PacketsReceived, st.PacketsSent, st.BadData,
        st.UnknownTypesReceived);
    printf("overruns %lu\n", st.Overruns);
    specialStats(40);
    specialStats(2);
    specialStats(0);
done:
    CloseDevice((struct IORequest*)wr);
    CloseDevice(&tr->tr_node);
    return 0;
}
