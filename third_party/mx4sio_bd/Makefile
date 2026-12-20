IOP_BIN = mx4sio_bd_mini.irx
IOP_SRC_DIR = src/
IOP_OBJS_DIR = obj/
IOP_INCS += -Isrc
IOP_CFLAGS += -DMINI_DRIVER
IOP_LIBS += -lgcc
IOP_OBJS = spi_sdcard_crc7.o spi_sdcard_driver.o crc16.o ioplib.o sio2man_hook.o mx4sio.o imports.o
all: $(IOP_OBJS_DIR) $(IOP_BIN)
$(IOP_OBJS_DIR):
	mkdir -p $@
include $(PS2SDK)/Defs.make
include $(PS2SDK)/samples/Makefile.iopglobal
