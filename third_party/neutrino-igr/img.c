// NULD: the loader's view of the game image, an ISO or the ISO inside a ZSO (zso.h, copied from NULD's src/).
// setup_dvd_iso and read_system_cnf go through img_seek / img_read instead of lseek64 / read (patch_neutrino.py,
// step 7); the game's own reads are decompressed on the IOP (cdvdman_emu device-fhi.c).
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "zso.h"
long long lseek64(int fd, long long offset, int whence);

static zso z;
static int zfd = -1; // the ZSO img_open found; any other fd is a plain file
static int64_t zpos;
static uint8_t sec[2048];

static int raw(void *f, uint64_t off, void *buf, unsigned n) // its last sector may be cut short
{
    int fd = *(int *)f;
    return lseek64(fd, off, SEEK_SET) == (int64_t)off && read(fd, buf, n) > 0;
}

int img_open(int fd) // 1 if fd is a ZSO: img_seek / img_read on it then read the ISO inside
{
    static int f;
    f = fd, zfd = -1, zpos = 0;
    if (zso_open(&z, raw, &f))
        return zfd = fd, 1;
    lseek64(fd, 0, SEEK_SET);
    return 0;
}

int64_t img_seek(int fd, int64_t off, int whence)
{
    if (fd != zfd)
        return lseek64(fd, off, whence);
    zpos = whence == SEEK_END ? (int64_t)z.size + off : whence == SEEK_CUR ? zpos + off : off;
    return zpos;
}

int img_read(int fd, void *buf, int n)
{
    if (fd != zfd)
        return read(fd, buf, n);
    if (zpos < 0 || zpos >= (int64_t)z.size)
        return 0;
    if (zpos + n > (int64_t)z.size)
        n = z.size - zpos;
    uint8_t *d = buf;
    for (int left = n; left;) {
        unsigned o = zpos % 2048, k = 2048 - o < (unsigned)left ? 2048 - o : (unsigned)left;
        if (!zso_read(&z, zpos / 2048, sec, 2048))
            return -1;
        memcpy(d, sec + o, k), d += k, zpos += k, left -= k;
    }
    return n;
}
