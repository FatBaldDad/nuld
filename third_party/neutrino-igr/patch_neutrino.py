"""Apply the ORBIT IGR integration edits to a Neutrino v1.9.0-beta5 checkout (cwd = neutrino root)."""
import re
from pathlib import Path


def edit(path, old, new, count=1):
    p = Path(path)
    s = p.read_text()
    assert s.count(old) == count, (path, old[:60], s.count(old))
    p.write_text(s.replace(old, new))


# 1. ee_core <-> loader interface: the IGR settings
edit("common/include/eecore_config.h",
     "    uint32_t mod_checksum_4k[EEC_MOD_CHECKSUM_COUNT];\n} __attribute__((packed, aligned(4)));",
     "    uint32_t mod_checksum_4k[EEC_MOD_CHECKSUM_COUNT];\n\n"
     "    // ORBIT: In Game Reset (0 = off). libpad button masks (PAD_* bits), and the ELF to return to\n"
     "    uint16_t IgrExitCombo;\n    uint16_t IgrOffCombo;\n    char IgrExitPath[64];\n"
     "    uint16_t IgrMenuCombo; // phase 13: opens the in-game menu\n"
     "    // ORBIT phase 16b: achievements telemetry (ra.c), the watch block in module storage; RaMbox NULL = off\n"
     "    uint32_t *RaWatch;\n    uint32_t RaCount;\n    uint32_t RaBytes;\n    uint8_t *RaMbox;\n"
     "    // NULD phase 19: titles for the unlock notice, EEC_RA_TITLE bytes each (u32 id, title + NUL)\n"
     "    uint8_t *RaTitles;\n    uint32_t RaTitleCount;\n"
     "    // ORBIT phase 18: the in-game menu's language\n"
     "    uint8_t IgrLang; // 0 Spanish, 1 English, 2 Portuguese\n"
     "} __attribute__((packed, aligned(4)));\n\n"
     "#define EEC_RA_TITLE 32 // NULD phase 19: one notice title in the watch list's tail\n"
     "#define EEC_RA_TITLES_MAGIC 0x4C544152 // \"RATL\": the tail's last word, after its count")

# 2. ee_core: build igr.c; hook libpad when the game asks for an IOP reset and right after its ELF is loaded
edit("ee/ee_core/Makefile", "cheat_engine.o cheat_api.o\n", "cheat_engine.o cheat_api.o \\\n       igr.o menu.o ra.o sys.o resetspu_irx.o\n")
edit("ee/ee_core/src/iopmgr.c", '#include "eecore_config.h"\n', '#include "eecore_config.h"\n#include "igr.h"\n')
edit("ee/ee_core/src/iopmgr.c",
     "    struct _iop_reset_pkt *reset_pkt = (struct _iop_reset_pkt *)sdd->src;\n\n    New_Reset_Iop2(",
     "    struct _iop_reset_pkt *reset_pkt = (struct _iop_reset_pkt *)sdd->src;\n\n"
     "    // ORBIT IGR: the game's code is in memory now, hook its libpad open call (as OPL syshook.c)\n"
     "    if (IGR_Enabled() && padOpen_hooked == 0)\n"
     "        padOpen_hooked = Install_PadOpen_Hook(0x00100000, 0x01ff0000, PADOPEN_HOOK);\n\n"
     "    // ORBIT ra.c: the agent's IOP buffer dies with this reset; no snapshot DMA until the new agent writes it\n"
     "    if (eec.RaMbox != NULL)\n"
     "        *(volatile u32 *)(0x20000000 | (u32)eec.RaMbox) = 0;\n\n"
     "    New_Reset_Iop2(")
edit("ee/ee_core/src/iopmgr.c",
     "//---------------------------------------------------------------------------\n// Replace SifSetDma, SifSetReg and SifGetReg syscalls in kernel\n",
     "//---------------------------------------------------------------------------\n"
     "// ORBIT IGR: put the original syscalls back before the IGR resets the IOP to the ROM modules\n"
     "void Remove_Kernel_Hooks(void)\n{\n"
     "    SetSyscall(__NR_SifSetDma, Old_SifSetDma);\n"
     "    SetSyscall(__NR_SifSetReg, Old_SifSetReg);\n"
     "    SetSyscall(__NR_SifGetReg, Old_SifGetReg);\n}\n\n"
     "//---------------------------------------------------------------------------\n// Replace SifSetDma, SifSetReg and SifGetReg syscalls in kernel\n")
edit("ee/ee_core/src/main.c", '#include "eecore_config.h"\n', '#include "eecore_config.h"\n#include "igr.h"\n')
edit("ee/ee_core/src/main.c",
     "            apply_patches(argv[0]);\n",
     "            apply_patches(argv[0]);\n"
     "            if (IGR_Enabled()) // ORBIT IGR: hook libpad in the freshly loaded game\n"
     "                padOpen_hooked = Install_PadOpen_Hook(0x00100000, 0x01ff0000, PADOPEN_HOOK);\n")

# 3. loader: -igr=<mask> (exit), -igroff=<mask> (power off), -igrexit=<elf path>
edit("ee/loader/src/main.c",
     '        else if (!strncmp(argv[i], "-qb", 3))\n',
     '        else if (!strncmp(argv[i], "-igr=", 5)) // ORBIT IGR\n'
     '            igr_exit = strtoul(&argv[i][5], NULL, 0);\n'
     '        else if (!strncmp(argv[i], "-igroff=", 8))\n'
     '            igr_off = strtoul(&argv[i][8], NULL, 0);\n'
     '        else if (!strncmp(argv[i], "-igrexit=", 9))\n'
     '            igr_path = &argv[i][9];\n'
     '        else if (!strncmp(argv[i], "-igrmenu=", 9))\n'
     '            igr_menu = strtoul(&argv[i][9], NULL, 0);\n'
     '        else if (!strncmp(argv[i], "-qb", 3))\n')
edit("ee/loader/src/main.c",
     "static int parse_cmdline_args(int argc, char *argv[], int *out_iELFArgcStart)\n",
     "static unsigned igr_exit, igr_off, igr_menu; // ORBIT IGR settings, copied into sys.eecore before ee_core starts\n"
     "static const char *igr_path = \"\";\n\n"
     "static int parse_cmdline_args(int argc, char *argv[], int *out_iELFArgcStart)\n")
edit("ee/loader/src/main.c",
     "    *set_ee_core = sys.eecore;",
     "    sys.eecore.IgrExitCombo = igr_exit; // ORBIT IGR\n"
     "    sys.eecore.IgrOffCombo  = igr_off;\n"
     "    sys.eecore.IgrMenuCombo = igr_menu;\n"
     "    strncpy(sys.eecore.IgrExitPath, igr_path, sizeof(sys.eecore.IgrExitPath) - 1);\n"
     "    *set_ee_core = sys.eecore;")
edit("ee/loader/src/main.c",
     '    printf("  -qb               Quick-Boot directly into load environment\\n");\n',
     '    printf("  -qb               Quick-Boot directly into load environment\\n");\n'
     '    printf("  -igr=<mask>       ORBIT: libpad button mask that returns to -igrexit (0 = off)\\n");\n'
     '    printf("  -igroff=<mask>    ORBIT: libpad button mask that powers the console off\\n");\n'
     '    printf("  -igrexit=<elf>    ORBIT: ELF to run on return, read by the ROM IOP (rom0:OSDSYS = reboot)\\n");\n'
     '    printf("  -igrmenu=<mask>   ORBIT: libpad button mask that opens the in-game menu\\n");\n')
# 4. loader: write the D-cache back before ee_core starts. It copies ee_core and patches the kernel's code through
#    the cache, then ExecPS2s without a flush (ps2sdk's own ELF loaders flush first). On the console some builds of
#    ee_core never started (black screen) while PCSX2, which does not model the caches, ran them all
edit("ee/loader/src/main.c",
     "    ExecPS2((void *)eh->entry, NULL, ee_core_argc, ee_core_argv);",
     "    FlushCache(0); // ORBIT: see patch_neutrino.py\n"
     "    FlushCache(2);\n"
     "    ExecPS2((void *)eh->entry, NULL, ee_core_argc, ee_core_argv);")

# 5. phase 13 (in-game menu): GSM records the game's DISPFB1/2 and PMODE writes, so the menu knows the shown frame.
#    The breakpoint mask widens from PMODE/SMODE2/DISPLAY1/2 to the whole 0x00-0xF0 block (DISPFB1 is 0x70,
#    DISPFB2 0x90); the extra registers pass through. Without -gsm, GSM runs capture-only when the menu is on: no
#    SetGsCrt hook, every value written as is
G = "ee/ee_core/src/gsm_api.c"
edit("ee/mini/include/gs_privileged.h", "#define GS_REG_DISPLAY1 ",
     "#define GS_REG_DISPFB1  ((vu64 *)0x12000070)\n#define GS_REG_DISPFB2  ((vu64 *)0x12000090)\n#define GS_REG_DISPLAY1 ")
edit(G, "    u64 last_display1;\n    u64 last_display2;\n};",
     "    u64 last_display1;\n    u64 last_display2;\n"
     "    u64 last_dispfb1; // ORBIT: the shown frame, for the in-game menu\n"
     "    u64 last_dispfb2;\n"
     "    u64 last_pmode;\n"
     "    u64 last_smode2;\n};")
edit(G, "            pstate->last_display1 = value;\n            *dest = mod_DISPLAY(pstate, value);",
     "            pstate->last_display1 = value;\n"
     "            *dest = pstate->GsmVideoMode == EECORE_GSM_VMODE_NONE ? value : mod_DISPLAY(pstate, value);")
edit(G, "            pstate->last_display2 = value;\n            *dest = mod_DISPLAY(pstate, value);",
     "            pstate->last_display2 = value;\n"
     "            *dest = pstate->GsmVideoMode == EECORE_GSM_VMODE_NONE ? value : mod_DISPLAY(pstate, value);")
edit(G, "        case (u32)GS_REG_SMODE2:\n            // Store game requested mode\n",
     "        case (u32)GS_REG_SMODE2:\n"
     "            pstate->last_smode2 = value; // ORBIT\n"
     "            if (pstate->GsmVideoMode == EECORE_GSM_VMODE_NONE) { // ORBIT: capture only\n"
     "                *dest = value;\n"
     "                break;\n"
     "            }\n"
     "            // Store game requested mode\n")
edit(G, "        case (u32)GS_REG_PMODE:\n        case (u32)GS_REG_SIGLBLID:\n            *dest = value;\n"
        "            break;\n        default:\n            BGERROR(COLOR_FUNC_GSM, 4);",
     "        case (u32)GS_REG_PMODE:\n"
     "            pstate->last_pmode = value; // ORBIT\n"
     "            *dest = value;\n"
     "            break;\n"
     "        case (u32)GS_REG_DISPFB1: // ORBIT: the shown frame, for the in-game menu\n"
     "            pstate->last_dispfb1 = value;\n"
     "            *dest = value;\n"
     "            break;\n"
     "        case (u32)GS_REG_DISPFB2:\n"
     "            pstate->last_dispfb2 = value;\n"
     "            *dest = value;\n"
     "            break;\n"
     "        case (u32)GS_REG_SIGLBLID:\n            *dest = value;\n"
     "            break;\n        default:\n"
     "            if (((u32)dest & 0x1fffef0f) == 0x12000000) { // ORBIT: the rest of the wider mask passes through\n"
     "                *dest = value;\n"
     "                break;\n"
     "            }\n"
     "            BGERROR(COLOR_FUNC_GSM, 4);")
edit(G, "        default:\n            BGERROR(COLOR_FUNC_GSM, 3);",
     "        default:\n"
     "            if (((u32)source & 0x1fffef0f) == 0x12000000) { // ORBIT: wider mask, pass through\n"
     "                regs->gpr[rt] = *source;\n"
     "                break;\n"
     "            }\n"
     "            BGERROR(COLOR_FUNC_GSM, 3);")
edit(G, "    // Hook SetGsCrt\n    pstate->org_SetGsCrt = GetSyscallHandler(__NR_SetGsCrt);\n"
        "    SetSyscall(__NR_SetGsCrt, (void *)(((u32)(hook_SetGsCrt) & ~0xE0000000) | 0x80000000));\n",
     "    // Hook SetGsCrt (ORBIT: not in capture-only mode)\n"
     "    if (pstate->GsmVideoMode != EECORE_GSM_VMODE_NONE) {\n"
     "        pstate->org_SetGsCrt = GetSyscallHandler(__NR_SetGsCrt);\n"
     "        SetSyscall(__NR_SetGsCrt, (void *)(((u32)(hook_SetGsCrt) & ~0xE0000000) | 0x80000000));\n"
     "    }\n")
edit(G, "_ee_mtdabm(0x1fffef5f);", "_ee_mtdabm(0x1fffef0f); // ORBIT: was 0x1fffef5f")
edit(G, "        _ee_mtdabm(0x1fffff5f);\n    }\n}\n",
     "        _ee_mtdabm(0x1fffff0f); // ORBIT: was 0x1fffff5f\n    }\n"
     "    if (pstate->GsmVideoMode == EECORE_GSM_VMODE_NONE) // ORBIT: no SetGsCrt hook arms it later\n"
     "        _ee_enable_bpc(EE_BPC_DWE | EE_BPC_DUE | EE_BPC_DKE);\n}\n")
edit(G, "    SetSyscall(__NR_SetGsCrt, pstate->org_SetGsCrt);\n}\n",
     "    if (pstate->org_SetGsCrt != NULL) // ORBIT: not hooked in capture-only mode\n"
     "        SetSyscall(__NR_SetGsCrt, pstate->org_SetGsCrt);\n}\n\n"
     "// ORBIT: the game's latest writes (0 = not seen yet): DISPFB1, DISPFB2, PMODE, DISPLAY1, DISPLAY2, SMODE2\n"
     "void GSM_GetDisplay(u64 out[6])\n{\n"
     "    out[0] = state.last_dispfb1;\n"
     "    out[1] = state.last_dispfb2;\n"
     "    out[2] = state.last_pmode;\n"
     "    out[3] = state.last_display1;\n"
     "    out[4] = state.last_display2;\n"
     "    out[5] = state.last_smode2;\n}\n")
edit("ee/ee_core/src/main.c",
     "if ((eec.GsmVideoMode != EECORE_GSM_VMODE_NONE) && ((eec.flags & EECORE_FLAG_UNHOOK) == 0)) {",
     "if ((eec.GsmVideoMode != EECORE_GSM_VMODE_NONE || eec.IgrMenuCombo) && ((eec.flags & EECORE_FLAG_UNHOOK) == 0)) {")

# 6. phase 16b, achievements: -ra=<watch list file>. The list goes after the modules and cheats (it never changes);
#    the 64-byte mailbox and the snapshot buffer, which change every frame, go past the 32 x 4 KB module checksum
#    that ee_core verifies on every IOP reset. The agent (raagent.irx, loaded by the launcher's -cfg=ra) gets the
#    mailbox address as "mbox=<hex>": a placeholder appended before the modules are installed, filled in after
L = "ee/loader/src/main.c"
edit(L, '        else if (!strncmp(argv[i], "-igrmenu=", 9))\n',
     '        else if (!strncmp(argv[i], "-ra=", 4)) // ORBIT phase 16b\n'
     '            ra_path = &argv[i][4];\n'
     '        else if (!strncmp(argv[i], "-igrlang=", 9)) // ORBIT phase 18\n'
     '            igr_lang = !strcmp(&argv[i][9], "en") ? 1 : !strcmp(&argv[i][9], "pt") ? 2 : 0;\n'
     '        else if (!strncmp(argv[i], "-igrmenu=", 9))\n')
edit(L, 'static const char *igr_path = "";\n',
     'static const char *igr_path = "";\n'
     'static const char *ra_path; // ORBIT phase 16b: watch list file\n'
     'static int igr_lang;        // ORBIT phase 18: in-game menu in English (1) or Portuguese (2)\n')
edit(L, '    printf("  -igrmenu=<mask>   ORBIT: libpad button mask that opens the in-game menu\\n");\n',
     '    printf("  -igrmenu=<mask>   ORBIT: libpad button mask that opens the in-game menu\\n");\n'
     '    printf("  -ra=<file>        ORBIT: RetroAchievements watch list for raagent.irx (phase 16b)\\n");\n'
     '    printf("  -igrlang=<es|en|pt>  ORBIT: language of the in-game menu (phase 18)\\n");\n')
edit(L, "static int parse_cmdline_args(int argc, char *argv[], int *out_iELFArgcStart)\n", r'''#include "../../../common/include/ra_snap.h"
// ORBIT phase 17: the watch list file is read while the boot environment's devices are still there (before the IOP
// reboot into the load environment: without -qb, a nuld game, mass0: is gone by ra_place). Heap, not BSS: a 16 KB
// static array in this loader broke every launch (phase 16b)
static uint8_t *ra_file;
static int ra_file_len;
static void ra_read(const char *path)
{
    int fd = open(path, O_RDONLY), n = fd < 0 ? -1 : lseek(fd, 0, SEEK_END);
    if (n > 0 && n <= 16 + 4 * RA_WATCH_MAX + 8 + 8 * RA_NODE_MAX + 128 * EEC_RA_TITLE + 8 && (ra_file = malloc(n)) != NULL) {
        lseek(fd, 0, SEEK_SET);
        ra_file_len = read(fd, ra_file, n);
    }
    if (fd >= 0)
        close(fd);
    printf("ORBIT ra: %s read, %d bytes\n", path, ra_file_len);
}

// ORBIT phase 16b: place the watch list at end, the mailbox and snapshot buffer past the module checksum, and write
// the mailbox address into the agent's "mbox=00000000" argument. Returns the new end of module storage.
static uint8_t *ra_place(const char *path, irxtab_t *tab, uint8_t *end)
{
    struct ra_watch_file *h = (struct ra_watch_file *)ra_file;
    uint32_t i, sum = 0, *list = (uint32_t *)(((uint32_t)end + 15) & ~15);
    uint8_t *mbox;
    int k, d;
    if (ra_file == NULL || ra_file_len < (int)sizeof(*h) || h->magic != RA_WATCH_MAGIC || h->count == 0 ||
        h->count > RA_WATCH_MAX || ra_file_len < (int)(sizeof(*h) + 4 * h->count) || h->bytes > 1472 - 256) { // raagent's buffer
        printf("ORBIT ra: %s is not a watch list: no telemetry\n", path);
        return end;
    }
    memcpy(list, ra_file + sizeof(*h), 4 * h->count);
    for (i = 0; i < h->count; i++) {
        uint32_t z = RA_WATCH_SIZE(list[i]);
        if (z != 1 && z != 2 && z != 4)
            break;
        sum += z;
    }
    if (i < h->count || sum != h->bytes) {
        printf("ORBIT ra: %s has bad entries: no telemetry\n", path);
        return end;
    }
    end  = (uint8_t *)(list + h->count);
    mbox = (uint8_t *)sys.eecore.ModStorageStart + EEC_MOD_CHECKSUM_COUNT * 4096;
    if (end > mbox)
        mbox = (uint8_t *)(((uint32_t)end + 63) & ~63);
    memset(mbox, 0, 64 + RA_SNAP_TOTAL_FOR(h->bytes));
    for (i = 0; i < (uint32_t)tab->count; i++) {
        char *a = (char *)tab->modules[i].args;
        for (k = 0; a != NULL && k + 13 <= (int)tab->modules[i].arg_len; k++)
            if (!memcmp(a + k, "mbox=00000000", 13))
                for (d = 0; d < 8; d++)
                    a[k + 5 + d] = "0123456789abcdef"[((uint32_t)mbox >> (28 - 4 * d)) & 15];
    }
    sys.eecore.RaWatch = list;
    sys.eecore.RaCount = h->count;
    sys.eecore.RaBytes = h->bytes;
    sys.eecore.RaMbox  = mbox;
    // NULD phase 19: the launcher's tail of notice titles, {count, "RATL"} last, copied after the snapshot buffer
    uint8_t *t = mbox + 64 + RA_SNAP_TOTAL_FOR(h->bytes);
    uint32_t *tail = (uint32_t *)(ra_file + ra_file_len - 8), nt = 0;
    if (!(ra_file_len & 3) && tail[1] == EEC_RA_TITLES_MAGIC && tail[0] <= 128 &&
        ra_file_len >= (int)(sizeof(*h) + 4 * h->count + 8 + EEC_RA_TITLE * tail[0])) {
        nt = tail[0];
        memcpy(t, (uint8_t *)tail - EEC_RA_TITLE * nt, EEC_RA_TITLE * nt);
    }
    sys.eecore.RaTitles = t;
    sys.eecore.RaTitleCount = nt;
    printf("ORBIT ra: %u entries (%u bytes) at %p, mailbox %p, %u titles\n", (unsigned)h->count, (unsigned)h->bytes,
           list, mbox, (unsigned)nt);
    return t + EEC_RA_TITLE * nt;
}

static int parse_cmdline_args(int argc, char *argv[], int *out_iELFArgcStart)
''')
edit(L, "    uint8_t *irxptr_end = build_irx_table(sDVDFile != NULL);\n",
     "    if (ra_path != NULL) // ORBIT phase 16b: room for the mailbox address in the agent's arguments\n"
     "        for (i = 0; i < drv.mod.count; i++)\n"
     "            if (drv.mod.mod[i].args != NULL && !strcmp(drv.mod.mod[i].sFileName, \"raagent.irx\") &&\n"
     "                drv.mod.mod[i].arg_len + 14 <= 256) {\n"
     "                strcpy(drv.mod.mod[i].args + drv.mod.mod[i].arg_len, \"mbox=00000000\");\n"
     "                drv.mod.mod[i].arg_len += 14;\n"
     "            }\n"
     "    uint8_t *irxptr_end = build_irx_table(sDVDFile != NULL);\n")
edit(L, "    mod_ee_core.sFileName = sys.eecore_elf;\n",
     "    if (ra_path != NULL) // ORBIT phase 17: before the IOP reboot, while mass0: is still mounted\n"
     "        ra_read(ra_path);\n"
     "    mod_ee_core.sFileName = sys.eecore_elf;\n")
edit(L, "    // Add simple checksum over the module data\n",
     "    if (ra_path != NULL) // ORBIT phase 16b\n"
     "        irxptr_end = ra_place(ra_path, irxtable, irxptr_end);\n"
     "    sys.eecore.IgrLang = igr_lang; // ORBIT phase 18 (the menu's save buffer stays in ee_core: #12)\n\n"
     "    // Add simple checksum over the module data\n")

# 7. ZSO (LZ4-compressed ISO, OPL / maxcso format) from any FHI device: USB, MX4SIO, HDD exFAT, MMCE, udpfs. zso.c
#    is NULD's src/zso.c (build_neutrino.sh copies it). The loader reads the image's PVD, layer size and SYSTEM.CNF
#    through img.c; cdvdman_emu finds the ZSO header on its first read of file 0 (the game) and decompresses every
#    read of it, one 2048-byte block at a time (2048-byte ZSO blocks only, as OPL). Other files (VMC, the ones the game opens) pass through.
L = "ee/loader/src/"
edit("ee/loader/Makefile", "tomlc17.o iso_cnf.o\n", "tomlc17.o iso_cnf.o img.o zso.o # NULD: ZSO\n")
IMG = ("int img_open(int fd); // NULD: ZSO (img.c)\n"
       "int64_t img_seek(int fd, int64_t off, int whence);\nint img_read(int fd, void *buf, int n);\n")
LSEEK64 = "long long lseek64(int fd, long long offset, int whence);\n"
edit(L + "main.c", LSEEK64, LSEEK64 + IMG)
edit(L + "main.c", "    *out_iso_size = lseek64(fd, 0, SEEK_END);\n",
     "    if (img_open(fd))\n        printf(\"- ZSO\\n\");\n    *out_iso_size = img_seek(fd, 0, SEEK_END);\n")
edit(L + "main.c", "    lseek64(fd, 16 * 2048, SEEK_SET);\n    if (read(fd, buffer, sizeof(buffer)) != sizeof(buffer)) {",
     "    img_seek(fd, 16 * 2048, SEEK_SET);\n    if (img_read(fd, buffer, sizeof(buffer)) != sizeof(buffer)) {")
edit(L + "main.c", "    lseek64(fd, 16 * 2048 + 80, SEEK_SET);\n    if (read(fd, &layer0_lba_size, sizeof(layer0_lba_size))",
     "    img_seek(fd, 16 * 2048 + 80, SEEK_SET);\n    if (img_read(fd, &layer0_lba_size, sizeof(layer0_lba_size))")
edit(L + "main.c", "    lseek64(fd, (uint64_t)layer0_lba_size * 2048, SEEK_SET);\n    if (read(fd, buffer, sizeof(buffer)) == sizeof(buffer)) {",
     "    img_seek(fd, (uint64_t)layer0_lba_size * 2048, SEEK_SET);\n    if (img_read(fd, buffer, sizeof(buffer)) == sizeof(buffer)) {")
edit(L + "iso_cnf.c", LSEEK64, LSEEK64 + IMG)
edit(L + "iso_cnf.c", "lseek64(fd, ", "img_seek(fd, ", count=5)
# (every read of the image; read_file's stays, it reads rom0)
for buf, count in ("system_cnf_data", 1), ("iso_buf", 2), ("buf, SECTOR_SIZE", 1), ("ext_buf", 1):
    edit(L + "iso_cnf.c", "read(fd, " + buf, "img_read(fd, " + buf, count)
edit(L + "iso_cnf.c", "        return fd;\n    }\n", "        return fd;\n    }\n    img_open(fd);\n")
edit(L + "iso_cnf.c", "        return 0;\n    if (read_sector(fd, TOC_LBA", "        return 0;\n    img_open(fd);\n    if (read_sector(fd, TOC_LBA")
C = "iop/cdvdman_emu/"
# The IOP's restart cuts a transfer to the EE that is under way, and that blocks the link between the two for good: the
# in-game reset hung on yellow. This module is closed before sifman, with the interrupts off: let the transfer end first.
# Not for ever: the EE may have stopped its side
edit(C + "src/cdvdman.c", "int _shutdown(void)\n{\n    return 0;\n}\n",
     "int _shutdown(void)\n{\n"
     "    for (int i = 0; i < 0x40000 && *(volatile u32 *)0xbf801528 & 0x01000000; i++) // SIF0 is running\n        ;\n"
     "    return 0;\n}\n")
edit(C + "Makefile", "device-fhi.o\n", "device-fhi.o zso.o\n")
edit(C + "src/device-fhi.c", '#include "ioplib.h"\n', '#include "ioplib.h"\n#include "zso.h"\n')
edit(C + "src/device-fhi.c", "static uint32_t iso_lsn = 0;\n",
     "static uint32_t iso_lsn = 0;\n\n"
     "// NULD: the game as a ZSO (zso.h). Only cdvdman_read_thread reads (cdvdman_read.c, bounce path included)\n"
     "static zso z; // z.nblk is 0 for a plain ISO\n\n"
     "static int fhi_raw(void *f, uint64_t off, void *buf, unsigned n)\n{\n"
     "    (void)f;\n    return fp_fhi_read(FHI_FID_CDVD, buf, off / 512, n / 512) == (int)(n / 512);\n}\n")
# ZSO or not is decided from a header actually read: udpfs / MMCE report a size before their link answers, and a
# failed first read taken as "not a ZSO" would hand the game compressed bytes. iso_lsn is set last: other threads
# (sceCdSeek, the TOC) take it as the disc size
edit(C + "src/device-fhi.c", "    iso_lsn = (iso_size + 3) / 4;\n",
     "    uint32_t lsn = (iso_size + 3) / 4;\n"
     "    for (int i = 0; i < 50 && fp_fhi_read(FHI_FID_CDVD, z.in, 0, 1) != 1; i++) // NULD: up to 5 s\n"
     "        DelayThread(100 * 1000);\n"
     "    if (zso_open(&z, fhi_raw, NULL)) {\n"
     "        lsn = z.nblk;\n"
     "        M_DEBUG(\"ZSO: %u blocks, index shift %d\\n\", (unsigned int)z.nblk, z.shift);\n    }\n"
     "    iso_lsn = lsn;\n")
edit(C + "src/device-fhi.c", "    if (fp_fhi_read(fid, buffer, lsn * 4, sectors * 4) != (sectors * 4)) {",
     "    if (z.nblk && fid == FHI_FID_CDVD) // NULD\n"
     "        return zso_read(&z, lsn, buffer, sectors * 2048) ? SCECdErNO : SCECdErREAD;\n\n"
     "    if (fp_fhi_read(fid, buffer, lsn * 4, sectors * 4) != (sectors * 4)) {")
# TEST ONLY: limits for the waits of the in-game reset, see igr.c
R = "ee/mini/src/sifrpc.c"
edit(R, "static u8 pktbuf[128] ALIGNED(64);\n", "u8 pktbuf[128] ALIGNED(64);\n__attribute__((weak)) int igr_measure; // igr.c has the real ones\n__attribute__((weak)) u32 igr_count[2];\n__attribute__((weak)) int igr_late(void) { return 0; }\n")
edit("ee/mini/src/syscalls.S", "    SYSCALL WaitSema, __NR_WaitSema\n", "    SYSCALL WaitSema, __NR_WaitSema\n    SYSCALL PollSema, 0x45\n")
edit("ee/mini/include/kernel.h", "int WaitSema(int id);\n", "int WaitSema(int id);\nint PollSema(int id);\n")
edit(R, "    // Ready for the next one\n    iSifSetDChain();\n", "    // Ready for the next one\n    iSifSetDChain();\n    if (igr_measure)\n        igr_count[0]++, igr_count[1] += packet.header.cid == SIF_CMD_RPC_RDATA;\n")
edit(R, "        while (!(SifGetReg(SIF_REG_SMFLAG) & SIF_STAT_CMDINIT))\n            ;\n", "        while (!(SifGetReg(SIF_REG_SMFLAG) & SIF_STAT_CMDINIT))\n            if (igr_measure && igr_late())\n                return;\n")
edit(R, "    while (!sregs[SREG_RPCINIT])\n        ;\n", "    while (!sregs[SREG_RPCINIT])\n        if (igr_measure && igr_late())\n            return;\n")
edit(R, "    if (!(mode & SIF_RPC_M_NOWAIT)) {\n        WaitSema(cd->sema_id);\n        DeleteSema(cd->sema_id);\n    }\n",
     "    if (!(mode & SIF_RPC_M_NOWAIT)) {\n        if (igr_measure) {\n            while (PollSema(cd->sema_id) < 0)\n                if (igr_late()) {\n                    DeleteSema(cd->sema_id);\n"
     "                    return -E_SIF_PKT_SEND;\n                }\n        } else\n            WaitSema(cd->sema_id);\n        DeleteSema(cd->sema_id);\n    }\n")
# TEST ONLY: the network driver watches itself
X, S = "iop/smap/src/xfer.c", "iop/smap/src/smap.c"
edit(X, "static int tx_sema = -1;\n", "int tx_sema = -1;\nunsigned int d_frames, d_taken, d_asked; // TEST ONLY\n")
edit(X, "        if (!(ctrl_stat & SMAP_BD_RX_EMPTY)) {\n", "        if (!(ctrl_stat & SMAP_BD_RX_EMPTY)) {\n            d_frames++;\n")
edit(X, "                    if (g_rx_callback == NULL || g_rx_callback(length, g_hdr_buf, hdr_len) < 0)\n                        SMAP_REG16(SMAP_R_RXFIFO_RD_PTR) = pointer + LengthRounded;\n",
     "                    if (g_rx_callback == NULL || g_rx_callback(length, g_hdr_buf, hdr_len) < 0)\n                        SMAP_REG16(SMAP_R_RXFIFO_RD_PTR) = pointer + LengthRounded;\n                    else\n                        d_taken++;\n")
edit(X, "    // Wait up to 2 seconds for autonegotiation to complete.\n", "    const u8 *h = header;\n    if (headersize >= 38 && !(h[36] == 0x47 && (h[37] & 0xfe) == 0x12)) // not the console text and the achievements\n        d_asked++;\n    // Wait up to 2 seconds for autonegotiation to complete.\n")
edit(S, "static int InitPHY(struct SmapDriverData *SmapDrivPrivData)\n{\n", "static unsigned int d_ints, d_phy; // TEST ONLY\nextern unsigned int d_frames, d_taken, d_asked;\nextern int tx_sema;\n\nstatic int InitPHY(struct SmapDriverData *SmapDrivPrivData)\n{\n")
edit(S, "    LinkSpeed100M = 0;\n    if (EnableVerboseOutput != 0)\n", "    d_phy++;\n    LinkSpeed100M = 0;\n    if (EnableVerboseOutput != 0)\n")
edit(S, "    dev9IntrDisable(DEV9_SMAP_ALL_INTR_MASK);\n    iSetEventFlag(", "    d_ints++;\n    dev9IntrDisable(DEV9_SMAP_ALL_INTR_MASK);\n    iSetEventFlag(")
edit(S, "static inline int SetupNetDev(void)\n{\n", """static void d_restart(struct SmapDriverData *D)
{
    static const u16 regs[] = {SMAP_R_EMAC3_MODE1, SMAP_R_EMAC3_TxMODE1, SMAP_R_EMAC3_RxMODE, SMAP_R_EMAC3_INTR_ENABLE, SMAP_R_EMAC3_ADDR_HI, SMAP_R_EMAC3_ADDR_LO,
                               SMAP_R_EMAC3_PAUSE_TIMER, SMAP_R_EMAC3_INTER_FRAME_GAP, SMAP_R_EMAC3_TX_THRESHOLD, SMAP_R_EMAC3_RX_WATERMARK};
    u32 keep[10];
    int i;
    USE_SMAP_REGS;
    USE_SMAP_EMAC3_REGS;
    USE_SMAP_TX_BD;
    USE_SMAP_RX_BD;

    dev9IntrDisable(DEV9_SMAP_ALL_INTR_MASK);
    WaitSema(tx_sema);
    for (i = 0; i < 10; i++)
        keep[i] = SMAP_EMAC3_GET32(regs[i]);
    SMAP_EMAC3_SET32(SMAP_R_EMAC3_MODE0, 0);
    for (i = 0; i < 20 && ~SMAP_EMAC3_GET32(SMAP_R_EMAC3_MODE0) & (SMAP_E3_RXMAC_IDLE | SMAP_E3_TXMAC_IDLE); i++)
        DelayThread(1000);
    printf("smap: both off after %d ms, %08x\\n", i, SMAP_EMAC3_GET32(SMAP_R_EMAC3_MODE0));
    SMAP_EMAC3_SET32(SMAP_R_EMAC3_MODE0, SMAP_E3_SOFT_RESET);
    for (i = 0; i < 10 && SMAP_EMAC3_GET32(SMAP_R_EMAC3_MODE0) & SMAP_E3_SOFT_RESET; i++)
        DelayThread(1000);
    SMAP_REG8(SMAP_R_TXFIFO_CTRL) = SMAP_TXFIFO_RESET;
    SMAP_REG8(SMAP_R_RXFIFO_CTRL) = SMAP_RXFIFO_RESET;
    DelayThread(2000);
    SMAP_REG8(SMAP_R_BD_MODE) = 0;
    for (i = 0; i < SMAP_BD_MAX_ENTRY; i++) {
        tx_bd[i].ctrl_stat = 0;
        rx_bd[i].ctrl_stat = SMAP_BD_RX_EMPTY;
        rx_bd[i].length = 0;
        rx_bd[i].pointer = 0;
    }
    D->TxBufferSpaceAvailable = SMAP_TX_BUFSIZE;
    D->NumPacketsInTx = D->TxBDIndex = D->TxDNVBDIndex = D->RxBDIndex = 0;
    SMAP_REG16(SMAP_R_INTR_CLR) = DEV9_SMAP_ALL_INTR_MASK;
    for (i = 0; i < 10; i++) {
        SMAP_EMAC3_SET32(regs[i], keep[i]); // two statements
    }
    SMAP_EMAC3_SET32(SMAP_R_EMAC3_MODE0, SMAP_E3_TXMAC_ENABLE | SMAP_E3_RXMAC_ENABLE);
    SignalSema(tx_sema);
    dev9IntrEnable(DEV9_SMAP_INTR_MASK2);
}

static volatile unsigned int d_break[2] = {0x5ab07a6e, 0}; // the second word is set in the file: a way to try while all is well
static u32 d_found[9];

static void d_report(struct SmapDriverData *D)
{
    static const u8 regs[14] = {0, 1, 4, 5, 6, 16, 17, 20, 21, 22, 23, 25, 2, 3};
    u32 all = ~0, any = 0, v;
    u16 p[14];
    int i;
    USE_SPD_REGS;
    USE_SMAP_REGS;
    USE_SMAP_EMAC3_REGS;
    USE_SMAP_RX_BD;

    for (i = 0; i < 200; i++) {
        v = SMAP_EMAC3_GET32(SMAP_R_EMAC3_MODE0);
        all &= v;
        any |= v;
        DelayThread(100);
    }
    for (i = 0; i < 14; i++)
        p[i] = _smap_read_phy(D->emac3_regbase, regs[i]);
    printf("smap: emac %08x %08x %08x %08x %x\\n", all, any, SMAP_EMAC3_GET32(SMAP_R_EMAC3_MODE1), SMAP_EMAC3_GET32(SMAP_R_EMAC3_RxMODE), SMAP_EMAC3_GET32(SMAP_R_EMAC3_INTR_STAT));
    printf("smap: octets out %u in %u, int %04x %04x\\n", SMAP_EMAC3_GET32(SMAP_R_EMAC3_TX_OCTETS), SMAP_EMAC3_GET32(SMAP_R_EMAC3_RX_OCTETS), SPD_REG16(SPD_R_INTR_STAT), SPD_REG16(SPD_R_INTR_MASK));
    printf("smap: fifo in %02x %d %04x out %02x %d %04x\\n", SMAP_REG8(SMAP_R_RXFIFO_CTRL), SMAP_REG8(SMAP_R_RXFIFO_FRAME_CNT), SMAP_REG16(SMAP_R_RXFIFO_RD_PTR),
           SMAP_REG8(SMAP_R_TXFIFO_CTRL), SMAP_REG8(SMAP_R_TXFIFO_FRAME_CNT), SMAP_REG16(SMAP_R_TXFIFO_WR_PTR));
    printf("smap: phy %04x %04x an %04x %04x %04x 10 %04x 11 %04x\\n", p[0], p[1], p[2], p[3], p[4], p[5], p[6]);
    printf("smap: phy 14 %04x 15 %04x 16 %04x 17 %04x 19 %04x id %04x %04x\\n", p[7], p[8], p[9], p[10], p[11], p[12], p[13]);
    printf("smap: found %08x %08x %08x %u\\n", d_found[0], d_found[1], d_found[2], d_found[3]);
    printf("smap: found2 %08x %08x %08x %08x, %03x\\n", d_found[4], d_found[5], d_found[6], d_found[7], d_found[8]);
    printf("smap: frames %u taken %u ints %u phy %u link %d bd %d %x\\n", d_frames, d_taken, d_ints, d_phy, D->LinkStatus, D->RxBDIndex, rx_bd[D->RxBDIndex % SMAP_BD_MAX_ENTRY].ctrl_stat);
}

static void d_relink(struct SmapDriverData *D) // the PHY off: the driver's own link check starts it again
{
    int i;

    _smap_write_phy(D->emac3_regbase, SMAP_DsPHYTER_BMCR, SMAP_PHY_BMCR_PWDN);
    for (i = 0; i < 30 && D->LinkStatus; i++)
        DelayThread(100000);
    if (D->LinkStatus) // it did not notice
        InitPHY(D);
    for (i = 0; i < 100 && !D->LinkStatus; i++)
        DelayThread(100000);
    DelayThread(700000); // it still reads some registers
}

static void d_try(struct SmapDriverData *D, int way)
{
    u32 v;
    int i;
    USE_SMAP_EMAC3_REGS;

    switch (way) {
        case 1:
            SMAP_EMAC3_SET32(SMAP_R_EMAC3_MODE0, SMAP_E3_TXMAC_ENABLE);
            for (i = 0; i < 100 && !(SMAP_EMAC3_GET32(SMAP_R_EMAC3_MODE0) & SMAP_E3_RXMAC_IDLE); i++)
                DelayThread(1000);
            printf("smap: receiver off after %d ms, %08x\\n", i, SMAP_EMAC3_GET32(SMAP_R_EMAC3_MODE0));
            SMAP_EMAC3_SET32(SMAP_R_EMAC3_MODE0, SMAP_E3_TXMAC_ENABLE | SMAP_E3_RXMAC_ENABLE);
            break;
        case 2:
            d_restart(D);
            break;
        case 3:
            v = SMAP_EMAC3_GET32(SMAP_R_EMAC3_MODE1) & ~(SMAP_E3_FLOWCTRL_ENABLE | SMAP_E3_ALLOW_PF);
            SMAP_EMAC3_SET32(SMAP_R_EMAC3_MODE1, v);
            break;
        case 4:
            d_relink(D);
            d_restart(D);
            break;
        case 5: // without pause frames
        case 6: // 10 Mbit
            SmapConfiguration = way == 5 ? 0x1E0 : 0x060;
            d_relink(D);
            SmapConfiguration = 0x5E0;
            d_restart(D);
    }
}

static void d_thread(void *arg)
{
    struct SmapDriverData *D = &SmapDriverData;
    unsigned int taken = 0, asked = 0;
    int step = 0, secs = 0, told = 0;

    while (1) {
        DelayThread(4000000);
        secs += 4;
        if (d_break[1] && secs >= 12 && D->SmapIsInitialized) {
            printf("smap: TEST way %u\\n", d_break[1]);
            d_try(D, d_break[1]);
            d_report(D);
            d_break[1] = 0;
        }
        if (d_taken != taken || d_asked - asked < 2) {
            if (d_taken != taken && (step || (!told && secs >= 8))) {
                printf("smap: %s %d, taken %u\\n", step ? "HEARS AGAIN after step" : "WELL, start took", step ? step : secs, d_taken);
                d_report(D);
                step = 0;
                told = 1;
            }
            taken = d_taken;
            asked = d_asked;
            continue;
        }
        step = step % 6 + 1;
        printf("smap: DEAF at %d s, asked %u, now step %d\\n", secs, d_asked, step);
        d_report(D);
        d_try(D, step);
        taken = d_taken;
        asked = d_asked;
    }
}

static inline int SetupNetDev(void)
{
""")
edit(S, "    /* Reset FIFOs. */\n", """    d_found[0] = SMAP_EMAC3_GET32(SMAP_R_EMAC3_MODE0);
    d_found[1] = SMAP_EMAC3_GET32(SMAP_R_EMAC3_MODE1);
    d_found[2] = SMAP_EMAC3_GET32(SMAP_R_EMAC3_INTR_STAT);
    d_found[3] = SMAP_EMAC3_GET32(SMAP_R_EMAC3_RX_OCTETS);
    d_found[4] = SPD_REG16(SPD_R_INTR_STAT) << 16 | SMAP_REG8(SMAP_R_RXFIFO_FRAME_CNT) << 8 | SMAP_REG8(SMAP_R_TXFIFO_FRAME_CNT);
    d_found[5] = rx_bd[0].ctrl_stat << 16 | rx_bd[1].ctrl_stat;
    d_found[6] = SMAP_REG8(SMAP_R_BD_MODE) << 16 | _smap_read_phy(emac3_regbase, SMAP_DsPHYTER_BMCR);
    d_found[7] = _smap_read_phy(emac3_regbase, SMAP_DsPHYTER_BMSR) << 16 | _smap_read_phy(emac3_regbase, SMAP_DsPHYTER_PHYSTS);
    /* Reset FIFOs. */
""")
edit(S, "            return -2;\n        DelayThread(1000);\n    }\n", "            return -2;\n        DelayThread(1000);\n    }\n    d_found[8] = (9 - i) << 8;\n")
edit(S, "            return -3;\n        DelayThread(1000);\n    }\n", "            return -3;\n        DelayThread(1000);\n    }\n    d_found[8] |= (9 - i) << 4;\n")
edit(S, "            return -4;\n        DelayThread(1000);\n    }\n", "            return -4;\n        DelayThread(1000);\n    }\n    d_found[8] |= 9 - i;\n")
edit(S, "    SetEventFlag(SmapDriverData.Dev9IntrEventFlag, SMAP_EVENT_START);\n", """    SetEventFlag(SmapDriverData.Dev9IntrEventFlag, SMAP_EVENT_START);

    ThreadData.thread = (void *)&d_thread;
    ThreadData.priority = 0x7a;
    ThreadData.stacksize = 0x1000;
    if ((result = CreateThread(&ThreadData)) >= 0)
        StartThread(result, NULL);
""")
print("patched")
