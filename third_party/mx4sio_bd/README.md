# mx4sio_bd_mini.irx

The MX4SIO block device driver from [ps2sdk](https://github.com/ps2dev/ps2sdk) (`iop/sio/mx4sio_bd`, Academic Free
License 2.0, see ps2sdk's LICENSE), built by the Makefile in the repo root instead of the toolchain's copy.

Why: the `mx4sio_bd_mini.irx` in ps2dev v2.0 (`$PS2SDK/iop/irx/`, May 2026) is byte for byte the build of this
source **without** two later ps2sdk fixes. v1.5 shipped it, and a home move to an MX4SIO failed on a console with
launcher.elf's read-back not matching what was written. `src/` is that source (it rebuilds the toolchain's IRX
exactly: same MD5) plus:

- ps2sdk 20a90de55, "mx4sio: resume partial transfers at the next sector": after a multi-sector read or write
  stopped part way (a read token that did not come, a write the card rejected or took too long over), the retry
  started again at the **first** sector with the buffer moved on. A write put later data over the start of the range
  and left the end as it was; a read filled the buffer with the wrong sectors. Both reported success.
- ps2sdk 3e59cc207, "mx4sio: read and write buffers that are not word aligned" (an IOP address error otherwise).
- NULD's own, in `mx_sio2_dma_isr_tx` (mx4sio.c): a sector whose data the card rejects is not counted as written, so the retry
  sends it again (upstream still counts it, and the retry goes on from the next sector).

Drop this folder for the toolchain's IRX once a ps2dev release carries all three.
