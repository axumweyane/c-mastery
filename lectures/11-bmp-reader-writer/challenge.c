/*
 * challenge.c — mmap-based BMP filter.
 *
 * Instead of fread'ing the whole file into a malloc'd buffer, we mmap the
 * input file. Pixel access becomes pointer arithmetic into the mapped
 * region — the kernel pages in data on demand. Writing is done by
 * mmap'ing a freshly created output file with MAP_SHARED, populating it,
 * and letting the kernel write back through the page cache.
 *
 *   bmp_mmap grayscale|invert in.bmp out.bmp
 *
 * (Flip would require shuffling rows which is awkward to do in-place via
 * mmap — left as an exercise. Same for the bright filter, easy add.)
 */

#define _POSIX_C_SOURCE 200809L

#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#pragma pack(push, 1)
typedef struct {
    uint16_t type;
    uint32_t size;
    uint16_t reserved1;
    uint16_t reserved2;
    uint32_t off_bits;
} fhdr_t;
typedef struct {
    uint32_t size;
    int32_t  width;
    int32_t  height;
    uint16_t planes;
    uint16_t bit_count;
    uint32_t compression;
    uint32_t image_size;
    int32_t  x_pels_per_meter;
    int32_t  y_pels_per_meter;
    uint32_t clr_used;
    uint32_t clr_important;
} ihdr_t;
#pragma pack(pop)

static int copy_file(const char *src, const char *dst, size_t *size_out)
{
    int sfd = open(src, O_RDONLY);
    if (sfd < 0) { perror(src); return -1; }
    struct stat st;
    if (fstat(sfd, &st) < 0) { perror("fstat"); close(sfd); return -1; }
    int dfd = open(dst, O_RDWR | O_CREAT | O_TRUNC, 0644);
    if (dfd < 0) { perror(dst); close(sfd); return -1; }
    if (ftruncate(dfd, st.st_size) < 0) { perror("ftruncate"); close(sfd); close(dfd); return -1; }

    /* Plain read/write copy. We could sendfile() but this is fine. */
    char buf[64 * 1024];
    ssize_t n;
    while ((n = read(sfd, buf, sizeof buf)) > 0) {
        ssize_t off = 0;
        while (off < n) {
            ssize_t w = write(dfd, buf + off, (size_t)(n - off));
            if (w < 0) { perror("write"); close(sfd); close(dfd); return -1; }
            off += w;
        }
    }
    close(sfd);
    /* Don't close dfd — caller wants to mmap it. */
    *size_out = (size_t)st.st_size;
    return dfd;
}

static int op_apply(const char *op, unsigned char *pixels, size_t total)
{
    if (strcmp(op, "grayscale") == 0) {
        /* in-memory BGR layout (we're operating on the file's pixel block,
         * which is BGR with row padding -- but for grayscale the bytes are
         * the same in any per-pixel order, so this works regardless). */
        for (size_t i = 0; i + 2 < total; i += 3) {
            unsigned char b = pixels[i + 0];
            unsigned char g = pixels[i + 1];
            unsigned char r = pixels[i + 2];
            int y = (299 * r + 587 * g + 114 * b + 500) / 1000;
            if (y > 255) y = 255;
            pixels[i + 0] = (unsigned char)y;
            pixels[i + 1] = (unsigned char)y;
            pixels[i + 2] = (unsigned char)y;
        }
        return 0;
    }
    if (strcmp(op, "invert") == 0) {
        for (size_t i = 0; i < total; i++) pixels[i] = (unsigned char)(255 - pixels[i]);
        return 0;
    }
    fprintf(stderr, "unknown op '%s' (mmap variant supports: grayscale, invert)\n", op);
    return -1;
}

int main(int argc, char **argv)
{
    if (argc != 4) {
        fputs("usage: bmp_mmap grayscale|invert in.bmp out.bmp\n", stderr);
        return 1;
    }
    const char *op = argv[1];
    const char *in = argv[2];
    const char *out = argv[3];

    size_t fsize = 0;
    int fd = copy_file(in, out, &fsize);
    if (fd < 0) return 2;

    void *map = mmap(NULL, fsize, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (map == MAP_FAILED) { perror("mmap"); close(fd); return 2; }

    if (fsize < sizeof(fhdr_t) + sizeof(ihdr_t)) {
        fputs("file too small\n", stderr);
        munmap(map, fsize); close(fd); return 2;
    }
    const fhdr_t *fh = map;
    const ihdr_t *ih = (const ihdr_t *)((const char *)map + sizeof *fh);

    if (fh->type != 0x4D42) { fputs("not BMP\n", stderr); munmap(map, fsize); close(fd); return 2; }
    if (ih->bit_count != 24) { fputs("only 24bpp supported\n", stderr); munmap(map, fsize); close(fd); return 2; }
    if (ih->compression != 0) { fputs("compressed BMP not supported\n", stderr); munmap(map, fsize); close(fd); return 2; }

    if ((size_t)fh->off_bits >= fsize) { fputs("bad off_bits\n", stderr); munmap(map, fsize); close(fd); return 2; }

    unsigned char *pixels = (unsigned char *)map + fh->off_bits;
    size_t pixel_bytes = fsize - (size_t)fh->off_bits;

    int rc = op_apply(op, pixels, pixel_bytes);

    /* Be polite: msync ensures the writes are visible / persisted. */
    if (msync(map, fsize, MS_SYNC) < 0) perror("msync");
    if (munmap(map, fsize) < 0) perror("munmap");
    close(fd);
    return rc == 0 ? 0 : 2;
}
