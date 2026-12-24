/*
  igr.c - In Game Reset for Neutrino (ORBIT launcher fork, phase 12)

  Ported from Open PS2 Loader ee_core/src/padhook.c (commit 3e3f34e):
  Copyright 2009-2010, Ifcaro, jimmikaelkael & Polo
  Copyright 2006-2008 Polo
  Licenced under Academic Free License version 3.0
  PadOpen hooking inspired from ps2rd:
  Copyright (C) 2009 jimmikaelkael <jimmikaelkael@wanadoo.fr>
  Copyright (C) 2009 misfire <misfire@xploderfreax.de>

  Changes from OPL: the two combos are 16-bit libpad button masks passed by the frontend (eec.IgrExitCombo,
  eec.IgrOffCombo) instead of fixed L1+L2+R1+R2 + START+SELECT / L3+R3; exit resets the IOP to ROM, runs OPL's
  resetspu.irx, undoes Neutrino's kernel patches and LoadExecPS2s eec.IgrExitPath (the frontend passes rom0:OSDSYS:
  a reboot, FMCB then autoboots it); power off sends CDVD S-command 0x0F (the one cdvdman's sceCdPowerOff sends)
  straight from the VBLANK handler; the return shows its stage as the screen colour; no IGS screenshot.
*/

#include <kernel.h>
#include <iopcontrol.h>
#include <iopheap.h>
#include <loadfile.h>
#include <sbv_patches.h>
#include <sifcmd.h>
#include "iopmgr.h"
#include <sifrpc.h>
#include "ee_debug.h"
#include "util.h"
#include "eecore_config.h"
#include "cheat_api.h"
#include "gsm_api.h"
#include "igr.h"
#include "sys.h"
#include "padpatterns.h"

void DisableGSM(void); // gsm_api.c
void Remove_Kernel_Hooks(void); // iopmgr.c
extern unsigned char resetspu_irx[]; // resetspu/, built by tools/build_neutrino.sh
extern unsigned int size_resetspu_irx;

// EE registers (the local ee_regs.h shadows ps2sdk's): DMA enable, control, channel CHCRs, GS CSR
#define R_D_ENABLER ((vu32 *)0x1000f520)
#define R_D_ENABLEW ((vu32 *)0x1000f590)
#define R_D_CTRL    ((vu32 *)0x1000e000)
#define R_D_STAT    ((vu32 *)0x1000e010)
#define R_GS_CSR    ((vu64 *)0x12001000)
#define R_I_MASK    ((vu32 *)0x1000f010)
static vu32 *const dma_chcr[] = {(vu32 *)0x10008000, (vu32 *)0x10009000, (vu32 *)0x1000a000, (vu32 *)0x1000b000,
                                 (vu32 *)0x1000b400, (vu32 *)0x1000d000, (vu32 *)0x1000d400}; // not SIF 5-7

// CDVD registers, as OPL padhook.h
#define CDVD_R_NDIN ((volatile u8 *)0xBF402005)
#define CDVD_R_POFF ((volatile u8 *)0xBF402008)
#define CDVD_R_SCMD ((volatile u8 *)0xBF402016)
#define CDVD_R_SDIN ((volatile u8 *)0xBF402017) // write: S-command parameter; read: S-command status
#define CDVD_R_SDOUT ((volatile u8 *)0xBF402018) // S-command result
#define CDVD_S_BUSY 0x80
#define CDVD_S_NODATA 0x40

// Return progress, shown as the screen colour (the GS is reset, so its background is all that is displayed):
// blue thread awake, magenta RPC up, green IOP reset sent, yellow IOP rebooted, white LoadExecPS2 of the exit ELF,
// red LoadExecPS2 returned (then the browser)
#define STAGE(c) (*GS_REG_PMODE = 0, *GS_REG_BGCOLOR = (c))

typedef struct
{
    u32 option;
    int port;
    int slot;
    int number;
    u8 name[16];
} pad2socketparam_t;

typedef struct
{
    u32 *pattern;
    u32 *mask;
    int size;
    u16 type;
    u16 version;
} pattern_t;

#define IGR_LIBPAD  1
#define IGR_LIBPAD2 2
#define IGR_PAD_STABLE_V1 0x06
#define IGR_PAD_STABLE_V2 0x01
#define NB_PADOPEN_PATTERN 7

enum { IGR_NONE = 0, IGR_EXIT, IGR_POWEROFF, IGR_MENU };

static int (*scePadPortOpen)(int port, int slot, void *addr);
static int (*scePad2CreateSocket)(pad2socketparam_t *SocketParam, void *addr);

static struct
{
    u16 libpad, libversion;
    u8 *pad_buf;
    int vb_count, pos_buttons, pos_state, pos_frame; // buttons: 2 bytes, low byte first (libpad's active-low data)
    int action;
    u8 prev_frame;
} pad;

static struct
{
    int press, vb_count;
} power_button;

int padOpen_hooked = 0;
static int IGR_Thread_ID = -1, IGR_Intc_ID = -1;
// The thread's stack is ee_core's own main stack (linkfile stack84, 0x94000-0x95000): ee_core only runs on it before
// the game starts and when the game LoadExecPS2s, which deletes this thread anyway. The 64 KB ee_core region needs
// the room for the menu's saved pixels
#define IGR_STACK_SIZE (4 * 1024)
#define IGR_Stack ((u8 *)0x00094000)
extern void *_gp;

int IGR_Enabled(void) { return eec.IgrExitCombo || eec.IgrOffCombo || eec.IgrMenuCombo || eec.RaMbox; } // RaMbox: phase 16b runs in this handler too

static int pad_stable(const u8 *b)
{
    u8 state = b[pad.pos_state];
    return (pad.libpad == IGR_LIBPAD && state == IGR_PAD_STABLE_V1) || (pad.libpad == IGR_LIBPAD2 && state == IGR_PAD_STABLE_V2);
}

// libpad's area holds two pad_data copies that padman writes in turn; the newer frame counter wins (ps2sdk libpad.c
// padGetDmaStrNew / Old: 128-byte copies, 64 for rom0's old padman). Reading only the first froze the menu with an
// 8BitDo adapter (#11). libpad2: one copy as before
static const u8 *pad_now(void)
{
    const u8 *b = (const u8 *)UNCACHED_SEG(pad.pad_buf); // the IOP's padman fills it over SIF DMA, behind the cache
    if (pad.libpad == IGR_LIBPAD) {
        const u8 *b2 = b + (pad.libversion >= 0x0160 ? 128 : 64);
        if (*(const u32 *)(b + pad.pos_frame) < *(const u32 *)(b2 + pad.pos_frame))
            return b2;
    }
    return b;
}

u16 IGR_Buttons(void)
{
    const u8 *b = pad_now();
    if (pad.pad_buf == NULL || !pad_stable(b))
        return 0;
    return ~(b[pad.pos_buttons] | b[pad.pos_buttons + 1] << 8) & 0xFFFF;
}

// ---- Pause for the in-game menu (phase 13): the game's threads stop and its interrupts are held, nothing is reset.
// The SIF stays up (SBUS, DMA channels 5-7), so padman keeps filling the pad buffer the menu reads ----
static volatile int menu_open; // 1 the menu, 2 an achievement notice
static int box_want, box_wait; // phase 19: a menu (1) or notice (2) waiting for an idle GS, VBLANKs waited
static int menu_rearmed = 1;
static u32 paused_threads[8], intc_mask, dmac_mask; // what the pause took away, to give it back
static const u8 dmac_held[] = {0, 1, 2, 3, 4, 8, 9}; // not SIF 5-7

static void hold_interrupts(void) // interrupt handler context
{
    int i;
    intc_mask = *R_I_MASK;
    for (i = 0; i <= 14; i++)
        if (i != INTC_SBUS && (intc_mask & (1 << i)))
            iDisableIntc(i);
    dmac_mask = (*R_D_STAT >> 16) & 0x3ff;
    for (i = 0; i < (int)sizeof(dmac_held); i++)
        if (dmac_mask & (1 << dmac_held[i]))
            iDisableDmac(dmac_held[i]);
}

// From the IGR thread, at priority 0, when no game thread is running. Suspending the thread the VBLANK interrupted
// from the handler (iSuspendThread) left it READY but never scheduled again after ResumeThread (PCSX2: Black's main
// thread, ResumeThread -1); OPL does that too, but it never resumes
static void suspend_threads(void)
{
    int i;
    for (i = 1; i < 256; i++) {
        paused_threads[i / 32] &= ~(1 << (i % 32));
        if (i != IGR_Thread_ID && SuspendThread(i) >= 0)
            paused_threads[i / 32] |= 1 << (i % 32);
    }
}

static void game_resume(void) // the IGR thread, in reverse order
{
    int i;
    for (i = 0; i < (int)sizeof(dmac_held); i++)
        if (dmac_mask & (1 << dmac_held[i]))
            EnableDmac(dmac_held[i]);
    for (i = 0; i <= 14; i++)
        if (i != INTC_SBUS && (intc_mask & (1 << i)))
            EnableIntc(i);
    for (i = 1; i < 256; i++)
        if (paused_threads[i / 32] & (1 << (i % 32)))
            ResumeThread(i);
}

// Called from the interrupt handler, so it needs neither the SIF nor the IGR thread. S-command 0x0F with no
// parameter, as cdvdman's sceCdPowerOff (a stray parameter byte makes the mechacon reject it)
static void power_off(void)
{
    ee_kmode_enter();
    while (*CDVD_R_SDIN & CDVD_S_BUSY) // the IOP's cdvdman may be mid-command
        ;
    while (!(*CDVD_R_SDIN & CDVD_S_NODATA)) // drop a previous command's unread result
        (void)*CDVD_R_SDOUT;
    *CDVD_R_SCMD = 0x0F;
    for (;;)
        ;
}

// Undo the two kernel patches of Neutrino's loader (ee/loader/src/patch.c). Left in place, the LoadExecPS2 of
// OSDSYS / FMCB would start ee_core again instead of EELOAD, and the user memory clear would start at our modules
static void kernel_unpatch(void)
{
    u32 *p;
    DI();
    ee_kmode_enter();
    for (p = (u32 *)0x80001000; p < (u32 *)0x80030000; p++) // sbvpp_replace_eeload: lui s2 / ori s2 / li a3, 0
        if (p[0] == 0x8FA30010 && (p[1] >> 16) == 0x3C12 && (p[2] >> 16) == 0x3652 && p[3] == 0x24070000 &&
            p[4] == 0x18E00009) {
            p[1] = 0x0240302D; // daddu a2, s2, zero
            p[2] = 0x8FA50014; // lw    a1, 0x0014(sp)
            p[3] = 0x8C67000C; // lw    a3, 0x000C(v1)
            break;
        }
    for (p = (u32 *)0x80001000; p < (u32 *)0x80080000; p++) // sbvpp_patch_user_mem_clear: a0 = ModStorageEnd
        if ((p[0] >> 16) == 0x3C04 && (p[1] & 0xFC000000) == 0x0C000000 && (p[2] >> 16) == 0x3484 &&
            (p[0] << 16 | (p[2] & 0xFFFF)) == (u32)eec.ModStorageEnd) {
            p[0] = 0x3C040008; // lui a0, 0x0008
            p[2] = 0x34842000; // ori a0, a0, 0x2000
            break;
        }
    ee_kmode_exit();
    EI();
}


// Before the reboot, from the handler or the menu thread: stop every DMA but SIF (5, 6, 7) and reset the GS. Then
// (i)ResetEE(0x7E): OPL uses 0x7F, but bit 0 resets the whole DMAC, SIF included; a SIF transfer in flight then
// leaves the kernel's SIF queue stuck and the IOP reset never goes out
static void stop_dma_and_gs(void)
{
    int i;
    asm volatile("sync.l\n");
    u32 en = *R_D_ENABLER;
    *R_D_ENABLEW = en | 0x10000;
    (void)*R_D_CTRL;
    (void)*R_D_STAT;
    for (i = 0; i < (int)(sizeof(dma_chcr) / sizeof(dma_chcr[0])); i++)
        *dma_chcr[i] = 0;
    *R_D_ENABLEW = en;
    asm volatile("sync.l\n");
    *R_GS_CSR = 0x100;
    asm volatile("sync.l\n");
    while (*R_GS_CSR & 0x100)
        ;
}

// SifIopReset without its SifStopDma, as OPL's Reset_Iop: until it restarts, the IOP goes on sending to the EE. What is
// stopped on its way there is taken for the first packet of the new IOP, and nothing answers any more (a hang on yellow)
static int reset_iop(void)
{
    static SifCmdResetData_t pkt __attribute__((aligned(64))); // zeros: mode 0, no arguments
    SifDmaTransfer_t dmat = {&pkt, (void *)SifGetReg(SIF_SYSREG_SUBADDR), sizeof(pkt), SIF_DMA_ERT | SIF_DMA_INT_O};

    _iop_reboot_count++; // SifInitRpc starts anew
    pkt.header.psize = sizeof(pkt);
    pkt.header.cid = SIF_CMD_RESET_CMD;
    SifWriteBackDCache(&pkt, sizeof(pkt));
    SifSetReg(SIF_REG_SMFLAG, SIF_STAT_BOOTEND);
    if (!SifSetDma(&dmat, 1))
        return 0;
    SifSetReg(SIF_REG_SMFLAG, SIF_STAT_SIFINIT);
    SifSetReg(SIF_REG_SMFLAG, SIF_STAT_CMDINIT);
    SifSetReg(SIF_SYSREG_RPCINIT, 0);
    SifSetReg(SIF_SYSREG_SUBADDR, 0);
    return 1;
}

// ---- TEST ONLY, never for users ----
#define R_D5_CHCR ((vu32 *)0x1000c000)
#define R_D5_MADR ((vu32 *)0x1000c010)
#define R_D5_QWC  ((vu32 *)0x1000c020)
#define R_D6_CHCR ((vu32 *)0x1000c400)
#define R_D6_MADR ((vu32 *)0x1000c410)
#define R_D6_QWC  ((vu32 *)0x1000c420)
extern u8 pktbuf[128]; // sifrpc.c
int igr_measure, igr_failed;
u32 igr_count[2]; // packets of the old IOP after the reset command, and its reads of EE memory among them
static u32 igr_since;
static vu32 igr_test[2] = {0x5ab07a6f, 0}; // the second word is set from outside: low byte = call the watchdog on green or later (emulator), above it = which way + 1

static u32 cycles(void)
{
    u32 c;
    asm volatile("mfc0 %0, $9" : "=r"(c));
    return c;
}
int igr_late(void) // sifrpc.c asks this while it waits
{
    if (!igr_failed && cycles() - igr_since < 294912000) // 1 s
        return 0;
    return igr_failed = 1;
}
static void colour(int c, u32 ms)
{
    u32 t = cycles();
    STAGE((c & 1 ? 0xff : 0) | (c & 2 ? 0xff00 : 0) | (c & 4 ? 0xff0000 : 0));
    while (cycles() - t < ms * 294912)
        ;
}
static void show(u32 *w, int n) // black, then 12 colours a word, each another one than the one before (7 choices), then black
{
    int c = 0, i, j;
    w[n] = 0x5a5a5a5a;
    for (i = 0; i < n; i++)
        w[n] = (w[n] << 5 | w[n] >> 27) ^ w[i];
    colour(0, 700);
    for (i = 0; i <= n; i++) {
        u32 v = w[i];
        for (j = 0; j < 12; j++, v /= 7)
            colour(c = (c + 1 + v % 7) & 7, 100);
    }
    colour(c == 7 ? 3 : 7, 100);
    colour(0, 700);
}
static u32 cap(u32 v, u32 max) { return v > max ? max : v; }

// The watchdog: the overflow of the cycle counter is a level 2 exception, which a kernel that has stopped does not hold
// back. It saves what it finds, stops the link's DMA and goes on in wd_back, as the thread. wd[20]: the thread's status,
// wd[21]: 1 for the self test, which only comes back
u32 wd[24] __attribute__((aligned(64)));
void wd_entry(void);
__asm__("    .section .text.wd_entry,\"ax\",@progbits\n    .globl wd_entry\n    .p2align 4\n"
        "    .set push\n    .set noreorder\n    .set noat\n"
        "wd_entry:\n"
        "    lui   $26, %hi(wd)\n    lui   $27, 0x8000\n    or    $26, $26, $27\n    addiu $26, $26, %lo(wd)\n"
        "    .word 0x4080c800\n    sync.p\n    .word 0x4080c801\n    sync.p\n" // mtps $0, mtpc $0, 0: the counter stops
        "    lw    $27, 84($26)\n    beqz  $27, 1f\n    nop\n"
        "    sw    $0, 84($26)\n    eret\n    nop\n"
        "1:  sw    $31, 0($26)\n    sw    $29, 4($26)\n    sw    $2, 8($26)\n    sw    $4, 12($26)\n"
        "    mfc0  $2, $30\n    sw    $2, 16($26)\n" // ErrorEPC
        "    mfc0  $2, $14\n    sw    $2, 20($26)\n" // EPC
        "    mfc0  $2, $13\n    sw    $2, 24($26)\n" // Cause
        "    mfc0  $2, $12\n    sw    $2, 28($26)\n" // Status
        "    mfc0  $2, $8\n    sw    $2, 32($26)\n"  // BadVAddr
        "    mfc0  $2, $23\n    sw    $2, 36($26)\n" // BadPAddr
        "    lui   $27, 0xb000\n    ori   $27, $27, 0xc000\n" // the link's DMA
        "    lw    $2, 0($27)\n    sw    $2, 40($26)\n    lw    $2, 16($27)\n    sw    $2, 44($26)\n    lw    $2, 32($27)\n    sw    $2, 48($26)\n"
        "    lw    $2, 1024($27)\n    sw    $2, 52($26)\n    lw    $2, 1056($27)\n    sw    $2, 56($26)\n    sw    $0, 0($27)\n"
        "    lui   $27, 0xb000\n    ori   $27, $27, 0xe010\n" // the DMAC's interrupts
        "    lw    $2, 0($27)\n    sw    $2, 60($26)\n    andi  $2, $2, 0xffff\n    sw    $2, 0($27)\n"
        "    lui   $27, 0xb000\n    ori   $27, $27, 0xf000\n" // the other ones
        "    lw    $2, 16($27)\n    sw    $2, 68($26)\n    lw    $2, 0($27)\n    sw    $2, 64($26)\n    sw    $2, 0($27)\n    sync.l\n"
        "    lui   $2, %hi(wd_back)\n    addiu $2, $2, %lo(wd_back)\n    mtc0  $2, $30\n"
        "    lw    $2, 80($26)\n    ori   $2, $2, 4\n    mtc0  $2, $12\n    sync.p\n"
        "    lui   $29, 0x0009\n    ori   $29, $29, 0x4ff0\n    eret\n    nop\n"
        "    .set pop\n    .text\n");
static void wd_count(u32 ms) // the exception comes in ms, at most 7000; 0: never
{
    asm volatile(".word 0x4080c800\n\tsync.p"); // mtps $0
    if (ms)
        asm volatile("move $2, %0\n\t.word 0x4082c801\n\tsync.p\n\tlui $2, 0x8000\n\tori $2, $2, 0x003e\n\t.word 0x4082c800\n\tsync.p" // mtpc, mtps
                     :: "r"(0x80000000u - ms * 294912) : "$2");
}
static int wd_install(void) // and its self test
{
    u32 t;
    asm volatile("mfc0 %0, $12" : "=r"(t));
    wd[20] = t, wd[21] = 1;
    DI();
    ee_kmode_enter();
    ((vu32 *)0x80000080)[0] = 0x08000000 | ((u32)wd_entry & 0x0fffffff) >> 2;
    ((vu32 *)0x80000080)[1] = 0;
    ee_kmode_exit();
    EI();
    FlushCache(0);
    FlushCache(2);
    wd_count(10);
    for (t = cycles(); *(vu32 *)&wd[21] && cycles() - t < 40 * 294912;)
        ;
    wd_count(0);
    t = !*(vu32 *)&wd[21];
    wd[21] = 0;
    return t;
}
static void wd_fake(void)
{
    asm volatile("la $2, 1f\n\tmtc0 $2, $30\n\tmfc0 $2, $12\n\tori $2, $2, 4\n\tmtc0 $2, $12\n\tsync.p\n\tlui $3, 0x8000\n\tori $3, $3, 0x80\n\tjr $3\n\tnop\n1:" ::: "$2", "$3");
}

// Ways: 0 first cure; 1 the same, but wait until the reads of the game have ended; 2 first cure, with 4 MB on their way
// from the IOP, so that its restart cuts a transfer, and the rest is sent after the restart; 3 only the rest, for a cut that
// comes by itself. A cut transfer that nobody ends blocks the link in both directions for good (proven on the real console).
// Never a transfer of this channel in normal mode: there the first one stops the main processor for good (3 of 3)
#define R_I9_MADR ((vu32 *)0xbf801520) // the IOP's side of the link
#define R_I9_BCR  ((vu32 *)0xbf801524)
#define R_I9_CHCR ((vu32 *)0xbf801528)
static u32 finish(void) // send the rest of a cut transfer, from anywhere. How many words that took
{
    u32 t = cycles(), sent = 0, n, u;
    DI();
    ee_kmode_enter();
    while ((n = *R_D5_QWC) && cycles() - t < 500 * 294912) {
        n = n > 16 ? (n - 16) * 4 : 1; // the last ones one by one: some may lie in the link's buffer already
        *R_I9_CHCR = 0;
        *R_I9_MADR = 0;
        *R_I9_BCR = n > 1 ? n / 4 << 16 | 4 : 1 << 16 | 1;
        *R_I9_CHCR = 0x01000201;
        while (*R_I9_CHCR & 0x01000000 && cycles() - t < 500 * 294912)
            ;
        sent += n;
        for (u = cycles(); cycles() - u < 3000;) // 10 us
            ;
    }
    ee_kmode_exit();
    EI();
    return sent;
}
static int cure, tries, wd_ok, at; // at: how far the reset got
static u32 small, big; // the largest transfers seen while waiting, in qwords: below a sector, and from there
static int quiet(int *blocks) // until no block of a sector or more has arrived for 50 ms, 2 s at most. In 8 ms
{
    u32 t0 = cycles(), t = t0, was = 0, now;
    for (*blocks = 0; cycles() - t < 50 * 294912 && cycles() - t0 < 2000 * 294912u; was = now) {
        now = *R_D5_QWC;
        if (now >= 128)
            t = cycles();
        if (now <= was)
            continue;
        if (now < 128)
            small = now > small ? now : small;
        else
            ++*blocks, big = now > big ? now : big;
    }
    return cap((cycles() - t0) / (8 * 294912), 254);
}
static void unhook(void)
{
    static int done;
    if (done)
        return;
    Remove_Kernel_Hooks(); // our SifSetDma hook must not catch this reset
    done = 1, at = 26;
    DisableGSM(); // also its capture-only mode, armed for the menu
    at = 27;
    if (eec.CheatList != NULL)
        DisableCheats();
}
static void leave(int sent) // sent: the command has gone out before the watchdog came
{
    static SifRpcReceiveData_t rd[4];
    u32 w[36], t0, t1, boot, c5, q5, a5, c6, q6, n5, n6, left, last, was, now, flags, rest, sent2 = 0;
    int step, i, again, soft = 0;
    igr_measure = 1;
retry:
    igr_failed = 0, again = 0, left = 255, step = 1, at = 34, small = big = 0;
    if (wd_ok)
        wd_count(6500);
    if (soft) { // the new IOP still waits for its first packet: the same on another way
        t0 = cycles(), last = t0, n5 = n6 = flags = 0;
        SifStopDma();
        if (tries == 1) {
            *(vu32 *)0x1000f240 = 0;
            colour(5, 1);
            *(vu32 *)0x1000f240 = 0x100;
        } else if (tries == 2)
            *(vu32 *)0x1000f260 = 0xff, *(vu32 *)0x1000f240 = 0x100;
        else {
            DI();
            ee_kmode_enter();
            *(vu32 *)0xbd000040 = 0x20;
            ee_kmode_exit();
            EI();
        }
        _iop_reboot_count++;
        SifSetReg(SIF_SYSREG_RPCINIT, 0);
        SifSetReg(SIF_SYSREG_SUBADDR, 0);
        goto hello;
    }
    if (cure == 1)
        left = quiet(&again);
    if (cure == 2)
        for (i = 0; i < 4; i++)
            SifRpcGetOtherData(&rd[i], (void *)0, (void *)0x01000000, 0xffff0, SIF_RPC_M_NOWAIT);
    igr_count[0] = igr_count[1] = 0, flags = (*(vu32 *)0x1000f260 & 0xff) << 24;
    t0 = igr_since = cycles(), at = 1;
    if (sent)
        _iop_reboot_count++, sent = 0; // SifInitRpc starts anew
    else
        while (!reset_iop() && !igr_late())
            ;
    STAGE(COLOR_GREEN), at = 2;
    InitTLB(); // some games change the memory map (OPL: GT4, GTA)
    STAGE(0x20ff20), at = 3;
    if ((u8)igr_test[1] == 1)
        igr_test[1] = 0, wd_fake();

    for (last = t0, was = 0; !SifIopSync() && cycles() - t0 < 4u * 294912000; was = now)
        if ((now = *R_D5_MADR + *R_D5_QWC) != was)
            last = cycles();
    STAGE(0x40ff40), at = 4;
hello:
    boot = cycles() - t0;
    if (!soft)
        n5 = igr_count[0], n6 = igr_count[1]; // what follows is the new IOP's
    c5 = *R_D5_CHCR, q5 = *R_D5_QWC, a5 = *R_D5_MADR, c6 = *R_D6_CHCR, q6 = *R_D6_QWC;
    flags |= (*(vu32 *)0x1000f260 & 0xff) << 16 | (*(vu32 *)0x1000f240 & 0xffff);
    rest = 0;
    if (cure > 1 && !soft)
        rest = *R_D5_QWC, sent2 = finish();
    now = *R_D5_MADR;
    SifStopDma();
    at = 5;
    STAGE(COLOR_YELLOW), at = 6;
    if (wd_ok)
        wd_count(6500);
    t1 = igr_since = cycles();
    igr_failed = !SifIopSync();
    // Finish the SIF handshake with the new IOP (EELOAD cannot use it otherwise), and stop the game's SPU2 DMA (the
    // looping sound): left running, it hangs the BIOS's CLEARSPU when OSDSYS starts. Both as OPL
    if (!igr_failed)
        step = 2, SifInitRpc(0);
    t1 = cycles() - t1, at = 7;
    STAGE(0x20ffff);
    if (!igr_failed)
        step = 3, igr_since = cycles(), SifInitIopHeap();
    STAGE(0x40ffff), at = 8;
    if ((u8)igr_test[1] == 2)
        igr_test[1] = 0, wd_fake();
    if (!igr_failed)
        step = 4, igr_since = cycles(), SifLoadFileInit();
    STAGE(0x60ffff), at = 9;
    if (!igr_failed)
        step = 5, igr_since = cycles(), sbv_patch_enable_lmb();
    STAGE(0x80ffff), at = 10;
    if (!igr_failed)
        step = 6, igr_since = cycles(), SifExecModuleBuffer(resetspu_irx, size_resetspu_irx, 0, NULL, NULL);
    STAGE(0xa0ffff), at = 11;
    if (!igr_failed)
        step = 0;
    wd_count(0);
    w[0] = 0xd0000000 | (cure & 3) << 26 | tries << 24 | wd_ok << 23 | step << 20 | left << 12 | cap(n5, 63) << 6 | cap(n6, 63);
    w[1] = (c5 >> 8 & 1) << 31 | cap(q5, 0x7fff) << 16 | (c6 >> 8 & 1) << 15 | cap(q6, 0x7fff);
    w[2] = cap(boot / 2949, 65535) << 16 | cap(t1 / 2949, 65535); // in 10 us
    w[3] = a5, w[4] = cap((last - t0) / 2949, 65535), w[5] = cure > 1 ? rest : again, w[6] = cure > 1 ? sent2 : big << 16 | small, w[7] = flags, w[8] = now, i = 9;
    if (step) {
        for (; i < 15; i++)
            w[i] = ((vu32 *)UNCACHED_SEG(pktbuf))[i - 9];
        w[i++] = *R_D5_CHCR, w[i++] = *R_D5_QWC << 16 | *R_D6_QWC, w[i++] = *R_D5_MADR, w[i++] = *R_D6_CHCR, w[i++] = SifGetReg(SIF_REG_SMFLAG);
        w[i++] = *R_D_STAT, w[i++] = *(vu32 *)0x1000f240; // and the other side of the link: its two channels and what lies in its buffer
        DI();
        ee_kmode_enter();
        for (t0 = 0xbf801520; t0 < 0xbf80153c; t0 += t0 == 0xbf801528 ? 8 : 4)
            w[i++] = *(vu32 *)t0;
        t0 = 0xbc000000 + (*(vu32 *)0xb000f210 & 0x1ffff0);
        for (t1 = 0; t1 < 16; t1 += 4)
            w[i++] = *(vu32 *)(t0 + t1);
        ee_kmode_exit();
        EI();
    }
    do
        show(w, i);
    while (step && tries == 3); // for good
    if (step) {
        tries++;
        if (step == 2) {
            soft = 1;
            goto retry;
        }
        soft = 0;
        SifStopDma();
        SifSetDChain();
        sent = !SifGetReg(SIF_SYSREG_SUBADDR); // the command is out, and the old IOP did not take it: let it go on
        cure = 1;
        goto retry;
    }
    igr_measure = 0;
    services_exit();
    // Leave as any program does: LoadExecPS2 drops the game's threads and handlers, and the BIOS's EELOAD loads the
    // exit ELF (rom0:OSDSYS: a reboot, FMCB then autoboots ORBIT). OSDSYS hangs when started by a bare ExecPS2
    kernel_unpatch();
    FlushCache(0);
    FlushCache(2); // the kernel code just changed
    STAGE(COLOR_WHITE);
    LoadExecPS2(eec.IgrExitPath, 0, NULL);
    STAGE(COLOR_RED);
    Exit(0);
}
__attribute__((used)) void wd_back(void) // where the watchdog goes on, on the thread's stack
{
    u32 w[24], *k = (u32 *)0x80078000; // where the kernel leaves the registers of an exception it stops at
    int i;
    w[0] = 0xd0700000 | (cure & 3) << 26 | tries << 24 | wd_ok << 23 | at << 12;
    for (i = 0; i < 18; i++)
        w[i + 1] = wd[i];
    ee_kmode_enter();
    w[19] = k[560 / 4], w[20] = k[556 / 4], w[21] = k[496 / 4], w[22] = k[304 / 4];
    ee_kmode_exit();
    show(w, 23);
    show(w, 23);
    if (tries == 3)
        for (;;)
            show(w, 23);
    cure = 1, tries++;
    if (!(*R_D5_CHCR & 0x100))
        SifSetDChain();
    unhook();
    leave(!SifGetReg(SIF_SYSREG_SUBADDR)); // 0: the command is out
}

static void IGR_Thread(void *arg)
{
    (void)arg;
    wd_ok = wd_install();
    for (;;) { // woken by the interrupt handler: the menu (game paused), or the reboot combo
        SleepThread();
        if (!menu_open)
            break;
        suspend_threads();
        int item = MENU_CANCEL;
        if (menu_open == 2)
            Notice_Run(ra_note_id, ra_note_points);
        else
            item = Menu_Run();
        if (item == MENU_OFF)
            power_off();
        if (item == MENU_REBOOT) { // as the reboot combo: the game stays paused, its interrupts held
            stop_dma_and_gs();
            ResetEE(0x7E);
            break;
        }
        game_resume();
        menu_open = 0;
        ChangeThreadPriority(IGR_Thread_ID, 127);
    }
    wd_count(wd_ok ? 2000 : 0); // also stops the counters some games start (GT4)
    STAGE(COLOR_BLUE), at = 20;
    cure = igr_test[1] >> 8 ? (igr_test[1] >> 8) - 1 : (cycles() >> 12) & 1;
    if ((u8)igr_test[1] == 3)
        igr_test[1] = 0, wd_fake();
    SifInitRpc(0);
    STAGE(COLOR_MAGENTA), at = 25;
    unhook();
    leave(0);
}

static int IGR_Intc_Handler(int cause)
{
    static int fired;
    (void)cause;
    if (fired) { // the return is under way: running again would reset the DMAC under the thread's SIF transfers
        ExitHandler();
        return 0;
    }
    if (pad.pad_buf != NULL) {
        const u8 *b = pad_now();
        u8 frame = b[pad.pos_frame];
        u16 pressed = ~(b[pad.pos_buttons] | b[pad.pos_buttons + 1] << 8) & 0xFFFF;

        if (pad_stable(b)) {
            // the frame counter moving means the buffer is alive; if it stops, ask for the hook again
            if (pad.vb_count++ >= 10) {
                padOpen_hooked = frame != pad.prev_frame;
                pad.prev_frame = frame;
                pad.vb_count = 0;
            }
            if (eec.IgrMenuCombo && pressed == eec.IgrMenuCombo) { // exact: no other button held
                if (menu_rearmed) // once per press: a menu that closes at once must not open again
                    pad.action = IGR_MENU, menu_rearmed = 0;
            } else if (eec.IgrExitCombo && pressed == eec.IgrExitCombo)
                pad.action = IGR_EXIT;
            else if (eec.IgrOffCombo && pressed == eec.IgrOffCombo)
                pad.action = IGR_POWEROFF;
            if (pressed != eec.IgrMenuCombo)
                menu_rearmed = 1;
        }
    }

    ee_kmode_enter();
    if ((*CDVD_R_NDIN & 0x20) && (*CDVD_R_POFF & 0x04)) { // power button: once = power off, twice = exit (OPL)
        power_button.press++;
        *CDVD_R_SDIN = 0x00;
        *CDVD_R_SCMD = 0x1B; // cancel the power off to catch a second press
    }
    if (power_button.press && power_button.vb_count++ >= 50)
        pad.action = power_button.press == 1 ? IGR_POWEROFF : IGR_EXIT;
    ee_kmode_exit();

    if (pad.action == IGR_POWEROFF)
        power_off();

    if (pad.action == IGR_MENU) {
        pad.action = IGR_NONE;
        if (!menu_open && !box_want)
            box_want = 1, box_wait = 0;
    }

    if (pad.action != IGR_NONE) {
        int i;
        fired = 1;
        for (i = 0; i <= 14; i++) // silence the game's interrupts (GS, VBLANK, timers...); SBUS stays for the SIF
            if (i != INTC_SBUS)
                iDisableIntc(i);
        stop_dma_and_gs();
        iResetEE(0x7E);
        for (i = 1; i < 256; i++)
            if (i != IGR_Thread_ID)
                iSuspendThread(i);
        iChangeThreadPriority(IGR_Thread_ID, 0);
        iWakeupThread(IGR_Thread_ID);
    } else if (box_want) { // the menu or a notice, once the GS is idle (2 s at most: then anyway, as before)
        if (Box_Drawable() || ++box_wait > 120) {
            menu_open = box_want, box_want = 0;
            hold_interrupts(); // this handler's VBLANK too: the menu thread reads the pad itself
            iChangeThreadPriority(IGR_Thread_ID, 0);
            iWakeupThread(IGR_Thread_ID);
        }
    } else if (RA_OnVblank() && !menu_open) // phase 16b: achievements telemetry, one snapshot a frame
        box_want = 2, box_wait = 0;         // phase 19: an unlock to show
    ExitHandler();
    return 0;
}

static void Set_libpad_Params(void *addr)
{
    DI();
    pad.pad_buf = addr;
    if (pad.libpad == IGR_LIBPAD) {
        if (pad.libversion >= 0x0160)
            pad.pos_buttons = 2, pad.pos_state = 112, pad.pos_frame = 88;
        else
            pad.pos_buttons = 10, pad.pos_state = 4, pad.pos_frame = 0;
    } else if (pad.libpad == IGR_LIBPAD2)
        pad.pos_buttons = 28, pad.pos_state = 4, pad.pos_frame = 124;
    EI();
}

static void Install_IGR(void)
{
    ee_thread_t t;
    power_button.press = power_button.vb_count = 0;
    pad.pad_buf = NULL;
    pad.vb_count = 0;
    pad.action = IGR_NONE;
    pad.prev_frame = 0;
    if (IGR_Thread_ID < 0) {
        t.gp_reg = &_gp;
        t.func = IGR_Thread;
        t.stack = (void *)IGR_Stack;
        t.stack_size = IGR_STACK_SIZE;
        t.initial_priority = 127;
        IGR_Thread_ID = CreateThread(&t);
        StartThread(IGR_Thread_ID, NULL);
    }
    if (IGR_Intc_ID < 0) {
        IGR_Intc_ID = AddIntcHandler(INTC_VBLANK_E, IGR_Intc_Handler, 0);
        EnableIntc(INTC_VBLANK_E);
    }
}

static int Hook_scePadPortOpen(int port, int slot, void *addr)
{
    int ret;
    if (port == 0 && slot == 0)
        Install_PadOpen_Hook(0x00100000, 0x01ff0000, PADOPEN_CHECK);
    ret = scePadPortOpen(port, slot, addr);
    if (port == 0 && slot == 0) {
        Install_IGR();
        Set_libpad_Params(addr);
    }
    return ret;
}

static int Hook_scePad2CreateSocket(pad2socketparam_t *SocketParam, void *addr)
{
    int ret;
    if (SocketParam == NULL || (SocketParam->port == 0 && SocketParam->slot == 0))
        Install_PadOpen_Hook(0x00100000, 0x01ff0000, PADOPEN_CHECK);
    ret = scePad2CreateSocket(SocketParam, addr);
    if (SocketParam == NULL || (SocketParam->port == 0 && SocketParam->slot == 0)) {
        Install_IGR();
        Set_libpad_Params(addr);
    }
    return ret;
}

// Find the game's libpad open function and redirect its callers (J/JAL, else stored pointers) to our hook
int Install_PadOpen_Hook(u32 mem_start, u32 mem_end, int mode)
{
    u32 *ptr, *ptr2, inst, pattern[1], mask[1];
    int i, found = 0, patched = 0;
    pattern_t pats[NB_PADOPEN_PATTERN] = {
        {padPortOpenpattern0, padPortOpenpattern0_mask, sizeof(padPortOpenpattern0), IGR_LIBPAD, 0x0211},
        {pad2CreateSocketpattern0, pad2CreateSocketpattern0_mask, sizeof(pad2CreateSocketpattern0), IGR_LIBPAD2, 0x0200},
        {pad2CreateSocketpattern1, pad2CreateSocketpattern1_mask, sizeof(pad2CreateSocketpattern1), IGR_LIBPAD2, 0x0200},
        {pad2CreateSocketpattern2, pad2CreateSocketpattern2_mask, sizeof(pad2CreateSocketpattern2), IGR_LIBPAD2, 0x0200},
        {padPortOpenpattern1, padPortOpenpattern1_mask, sizeof(padPortOpenpattern1), IGR_LIBPAD, 0x0210},
        {padPortOpenpattern2, padPortOpenpattern2_mask, sizeof(padPortOpenpattern2), IGR_LIBPAD, 0x0160},
        {padPortOpenpattern3, padPortOpenpattern3_mask, sizeof(padPortOpenpattern3), IGR_LIBPAD, 0x0150}};

    if (!IGR_Enabled())
        return 0;
    for (i = 0; i < NB_PADOPEN_PATTERN; i++) {
        ptr = (u32 *)mem_start;
        while (ptr) {
            ptr = find_pattern_with_mask(ptr, mem_end - (u32)ptr, pats[i].pattern, pats[i].mask, pats[i].size);
            if (!ptr)
                break;
            found = 1;
            if (pats[i].type == IGR_LIBPAD)
                scePadPortOpen = (void *)ptr;
            else
                scePad2CreateSocket = (void *)ptr;
            if (mode != PADOPEN_HOOK)
                break;
            u32 hook = pats[i].type == IGR_LIBPAD ? (u32)Hook_scePadPortOpen : (u32)Hook_scePad2CreateSocket;
            pattern[0] = 0x08000000 | (0x03ffffff & ((u32)ptr >> 2)); // J or JAL to it (bit 26 masked)
            mask[0] = 0xfbffffff;
            for (ptr2 = (u32 *)mem_start; (ptr2 = find_pattern_with_mask(ptr2, mem_end - (u32)ptr2, pattern, mask, sizeof(pattern)));) {
                inst = (ptr2[0] & 0xfc000000) | (0x03ffffff & (hook >> 2));
                _sw(inst, (u32)ptr2);
                patched = 1;
                pad.libpad = pats[i].type, pad.libversion = pats[i].version;
            }
            if (!patched) { // called through a pointer (JALR): replace the stored address
                pattern[0] = (u32)ptr;
                mask[0] = 0xffffffff;
                for (ptr2 = (u32 *)mem_start; (ptr2 = find_pattern_with_mask(ptr2, mem_end - (u32)ptr2, pattern, mask, sizeof(pattern)));) {
                    _sw(hook, (u32)ptr2);
                    patched = 1;
                    pad.libpad = pats[i].type, pad.libversion = pats[i].version;
                }
            }
            ptr += pats[i].size >> 2;
        }
        if (patched || (mode == PADOPEN_CHECK && found))
            break;
    }
    return patched;
}
