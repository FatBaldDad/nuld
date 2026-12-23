# resetspu.irx: Open PS2 Loader modules/iopcore/resetspu (AFL-3.0), unchanged. Run by the IGR after the IOP reset:
# stops the game's SPU2 DMA, which otherwise hangs the BIOS's CLEARSPU when OSDSYS starts.
# Built inside a Neutrino checkout as iop/resetspu (tools/build_neutrino.sh)
IOP_OBJS = resetspu.o
IOP_SRC_DIR = ./
IOP_BIN = resetspu.irx

include ../Rules.make
