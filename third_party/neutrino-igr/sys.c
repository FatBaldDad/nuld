/*
  sys.c - see sys.h. Numbers, structures and the memory map are ps2sdk's (ps2dev, http://www.ps2dev.org,
  Academic Free License version 2.0).
*/

#include "sys.h"

#define SYSCALL(name, number)                                                                              \
    __asm__(".pushsection .text." #name ", \"ax\", @progbits\n\t.set push\n\t.set noreorder\n\t.p2align 3\n\t" \
            ".globl " #name "\n" #name ":\n\tli $3, " #number "\n\tsyscall\n\tjr $31\n\tnop\n\t.set pop\n\t.popsection")

SYSCALL(ResetEE, 1);
SYSCALL(iResetEE, -1);
SYSCALL(Exit, 4);
SYSCALL(AddIntcHandler, 0x10);
SYSCALL(_EnableIntc, 0x14);
SYSCALL(_iDisableIntc, -0x1b);
SYSCALL(_iDisableDmac, -0x1d);
SYSCALL(CreateThread, 0x20);
SYSCALL(StartThread, 0x22);
SYSCALL(ChangeThreadPriority, 0x29);
SYSCALL(iChangeThreadPriority, -0x2a);
SYSCALL(iGetThreadId, -0x2f);
SYSCALL(iWakeupThread, -0x34);
SYSCALL(SuspendThread, 0x37);
SYSCALL(_iSuspendThread, -0x38);
SYSCALL(ResumeThread, 0x39);
SYSCALL(_SetTLBEntry, 0x56);
SYSCALL(iSifDmaStat, -0x76);
SYSCALL(GetMemorySize, 0x7f);
SYSCALL(_InitTLB, 0x82);

int _EnableIntc(int cause);
int _iDisableIntc(int cause);
int _iDisableDmac(int channel);
int iGetThreadId(void);
int _iSuspendThread(int id);
int _SetTLBEntry(u32 index, u32 page_mask, u32 entry_hi, u32 entry_lo0, u32 entry_lo1);
int GetMemorySize(void);
void _InitTLB(void);

int EnableIntc(int cause)
{
    int enabled = DIntr(), res = _EnableIntc(cause);
    __asm__ volatile("sync");
    if (enabled)
        EIntr();
    return res;
}

int iDisableIntc(int cause)
{
    int res = _iDisableIntc(cause);
    __asm__ volatile("sync");
    return res;
}

int iDisableDmac(int channel)
{
    int res = _iDisableDmac(channel);
    __asm__ volatile("sync");
    return res;
}

// The kernel's own cannot suspend the thread that runs: ps2sdk's leaves that one alone too, unless a helper thread
// of its own runs, which ee_core never had
int iSuspendThread(int id) { return iGetThreadId() == id ? -1 : _iSuspendThread(id); }

// The memory map of a 32 MB console: page mask, high and the two low halves of each entry
#define TLB_WIRED 31 // the kernel's and the default ones; the rest are the accelerated uncached mirror
static const u32 tlb[][4] = {
    {0x00000000, 0x70000000, 0x80000007, 0x00000007}, {0x00006000, 0xffff8000, 0x00001e1f, 0x00001f1f},
    {0x00000000, 0x10000000, 0x00400017, 0x00400053}, {0x00000000, 0x10002000, 0x00400097, 0x004000d7},
    {0x00000000, 0x10004000, 0x00400117, 0x00400157}, {0x00000000, 0x10006000, 0x00400197, 0x004001d7},
    {0x00000000, 0x10008000, 0x00400217, 0x00400257}, {0x00000000, 0x1000a000, 0x00400297, 0x004002d7},
    {0x00000000, 0x1000c000, 0x00400313, 0x00400357}, {0x00000000, 0x1000e000, 0x00400397, 0x004003d7},
    {0x0001e000, 0x11000000, 0x00440017, 0x00440415}, {0x0001e000, 0x12000000, 0x00480017, 0x00480415},
    {0x01ffe000, 0x1e000000, 0x00780017, 0x007c0017}, {0x0007e000, 0x00080000, 0x0000201f, 0x0000301f},
    {0x0007e000, 0x00100000, 0x0000401f, 0x0000501f}, {0x0007e000, 0x00180000, 0x0000601f, 0x0000701f},
    {0x001fe000, 0x00200000, 0x0000801f, 0x0000c01f}, {0x001fe000, 0x00400000, 0x0001001f, 0x0001401f},
    {0x001fe000, 0x00600000, 0x0001801f, 0x0001c01f}, {0x007fe000, 0x00800000, 0x0002001f, 0x0003001f},
    {0x007fe000, 0x01000000, 0x0004001f, 0x0005001f}, {0x007fe000, 0x01800000, 0x0006001f, 0x0007001f},
    {0x0007e000, 0x20080000, 0x00002017, 0x00003017}, {0x0007e000, 0x20100000, 0x00004017, 0x00005017},
    {0x0007e000, 0x20180000, 0x00006017, 0x00007017}, {0x001fe000, 0x20200000, 0x00008017, 0x0000c017},
    {0x001fe000, 0x20400000, 0x00010017, 0x00014017}, {0x001fe000, 0x20600000, 0x00018017, 0x0001c017},
    {0x007fe000, 0x20800000, 0x00020017, 0x00030017}, {0x007fe000, 0x21000000, 0x00040017, 0x00050017},
    {0x007fe000, 0x21800000, 0x00060017, 0x00070017}, {0x0007e000, 0x30100000, 0x0000403f, 0x0000503f},
    {0x0007e000, 0x30180000, 0x0000603f, 0x0000703f}, {0x001fe000, 0x30200000, 0x0000803f, 0x0000c03f},
    {0x001fe000, 0x30400000, 0x0001003f, 0x0001403f}, {0x001fe000, 0x30600000, 0x0001803f, 0x0001c03f},
    {0x007fe000, 0x30800000, 0x0002003f, 0x0003003f}, {0x007fe000, 0x31000000, 0x0004003f, 0x0005003f},
    {0x007fe000, 0x31800000, 0x0006003f, 0x0007003f},
};

void InitTLB(void)
{
    u32 i, n = sizeof(tlb) / sizeof(tlb[0]);

    if (GetMemorySize() != 32 * 1024 * 1024) {
        _InitTLB();
        return;
    }
    __asm__ volatile("mtc0 $0, $6\n\tsync.p"); // Wired
    for (i = 0; i < n; i++) {
        if (i == TLB_WIRED)
            __asm__ volatile("mtc0 %0, $6\n\tsync.p" : : "r"(i));
        _SetTLBEntry(i, tlb[i][0], tlb[i][1], tlb[i][2], tlb[i][3]);
    }
    for (; i < 48; i++)
        _SetTLBEntry(i, 0, 0xe0000000 + (i << 13), 0, 0);
}
