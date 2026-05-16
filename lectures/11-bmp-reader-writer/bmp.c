/*
 * bmp.c — read/write 24-bit BMP files and apply simple filters.
 *
 *   bmp grayscale|flip|invert  in.bmp out.bmp
 *   bmp bright                 in.bmp out.bmp <delta>
 *
 * Also provides a `bmp_make_pattern` mode to generate a synthetic test image:
 *   bmp_make_pattern out.bmp <width> <height>
 *
 * Limitations: only handles 24-bit uncompressed BMP. Other bit depths
 * fail with an explicit error.
 */

#define _POSIX_C_SOURCE 200809L

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* BMP headers.
 *
 * On x86_64 Linux these structs would already be 14 + 40 bytes naturally,
 * but other ABIs may align differently — so we use #pragma pack to be sure
 * we're matching the on-disk layout exactly. */

#pragma pack(push, 1)
typedef struct {
    uint16_t  type;           /* 'BM' = 0x4D42 */
    uint32_t  size;           /* total file size */
    uint16_t  reserved1;
    uint16_t  reserved2;
    uint32_t  off_bits;       /* offset to pixel data */
} bmp_file_header_t;

typedef struct {
    uint32_t  size;           /* 40 for BITMAPINFOHEADER */
    int32_t   width;
    int32_t   height;         /* positive = bottom-up, negative = top-down */
    uint16_t  planes;
    uint16_t  bit_count;      /* 24 for our purposes */
    uint32_t  compression;    /* 0 = BI_RGB (no compression) */
    uint32_t  image_size;
    int32_t   x_pels_per_meter;
    int32_t   y_pels_per_meter;
    uint32_t  clr_used;
    uint32_t  clr_important;
} bmp_info_header_t;
#pragma pack(pop)

typedef struct {
    int            width;
    int            height;
    unsigned char *pixels;    /* width*height*3, top-down, RGB-order in memory */
} bmp_image_t;

/* Each row is padded so its byte count is a multiple of 4. */
static size_t row_stride(int width)
{
    size_t raw = (size_t)width * 3u;
    return (raw + 3u) & ~(size_t)3u;
}

/* ---- read ---- */

static int bmp_read(const char *path, bmp_image_t *out)
{
    FILE *f = fopen(path, "rb");
    if (!f) { perror(path); return -1; }

    bmp_file_header_t fh;
    bmp_info_header_t ih;
    if (fread(&fh, sizeof fh, 1, f) != 1) { fputs("short read fh\n", stderr); fclose(f); return -1; }
    if (fread(&ih, sizeof ih, 1, f) != 1) { fputs("short read ih\n", stderr); fclose(f); return -1; }

    if (fh.type != 0x4D42) { fputs("not a BMP (bad magic)\n", stderr); fclose(f); return -1; }
    if (ih.bit_count != 24) { fputs("only 24bpp supported\n", stderr); fclose(f); return -1; }
    if (ih.compression != 0) { fputs("compressed BMP not supported\n", stderr); fclose(f); return -1; }
    if (ih.width <= 0 || ih.width > 32768 ||
        ih.height == 0 || ih.height < -32768 || ih.height > 32768) {
        fputs("bad dimensions\n", stderr); fclose(f); return -1;
    }

    int w = ih.width;
    int h_signed = ih.height;
    int h = h_signed < 0 ? -h_signed : h_signed;
    int bottom_up = h_signed > 0;

    if (fseek(f, (long)fh.off_bits, SEEK_SET) != 0) { fclose(f); return -1; }

    size_t stride = row_stride(w);
    unsigned char *row = malloc(stride);
    if (!row) { fclose(f); return -1; }

    size_t total = (size_t)w * (size_t)h * 3u;
    unsigned char *pixels = malloc(total);
    if (!pixels) { free(row); fclose(f); return -1; }

    for (int y = 0; y < h; y++) {
        if (fread(row, stride, 1, f) != 1) {
            fputs("short read row\n", stderr);
            free(row); free(pixels); fclose(f); return -1;
        }
        /* in-memory layout: top-down, RGB. BMP file is bottom-up, BGR. */
        int dst_y = bottom_up ? (h - 1 - y) : y;
        unsigned char *dst = pixels + (size_t)dst_y * (size_t)w * 3u;
        for (int x = 0; x < w; x++) {
            dst[x * 3 + 0] = row[x * 3 + 2];   /* R */
            dst[x * 3 + 1] = row[x * 3 + 1];   /* G */
            dst[x * 3 + 2] = row[x * 3 + 0];   /* B */
        }
    }
    free(row);
    fclose(f);
    out->width  = w;
    out->height = h;
    out->pixels = pixels;
    return 0;
}

/* ---- write ---- */

static int bmp_write(const char *path, const bmp_image_t *img)
{
    FILE *f = fopen(path, "wb");
    if (!f) { perror(path); return -1; }

    int w = img->width, h = img->height;
    size_t stride = row_stride(w);
    size_t pix_bytes = stride * (size_t)h;

    bmp_file_header_t fh = {
        .type      = 0x4D42,
        .size      = (uint32_t)(sizeof(bmp_file_header_t) + sizeof(bmp_info_header_t) + pix_bytes),
        .reserved1 = 0, .reserved2 = 0,
        .off_bits  = (uint32_t)(sizeof(bmp_file_header_t) + sizeof(bmp_info_header_t)),
    };
    bmp_info_header_t ih = {
        .size            = sizeof(bmp_info_header_t),
        .width           = w,
        .height          = h,         /* positive = bottom-up */
        .planes          = 1,
        .bit_count       = 24,
        .compression     = 0,
        .image_size      = (uint32_t)pix_bytes,
        .x_pels_per_meter= 2835,
        .y_pels_per_meter= 2835,
        .clr_used        = 0,
        .clr_important   = 0,
    };

    if (fwrite(&fh, sizeof fh, 1, f) != 1) { fclose(f); return -1; }
    if (fwrite(&ih, sizeof ih, 1, f) != 1) { fclose(f); return -1; }

    unsigned char *row = calloc(stride, 1);
    if (!row) { fclose(f); return -1; }

    for (int y = h - 1; y >= 0; y--) {  /* bottom-up */
        const unsigned char *src = img->pixels + (size_t)y * (size_t)w * 3u;
        for (int x = 0; x < w; x++) {
            row[x * 3 + 0] = src[x * 3 + 2];   /* B */
            row[x * 3 + 1] = src[x * 3 + 1];   /* G */
            row[x * 3 + 2] = src[x * 3 + 0];   /* R */
        }
        if (fwrite(row, stride, 1, f) != 1) {
            free(row); fclose(f); return -1;
        }
    }
    free(row);
    fclose(f);
    return 0;
}

/* ---- filters ---- */

static void filter_grayscale(bmp_image_t *img)
{
    size_t total = (size_t)img->width * (size_t)img->height;
    for (size_t i = 0; i < total; i++) {
        unsigned char r = img->pixels[i * 3 + 0];
        unsigned char g = img->pixels[i * 3 + 1];
        unsigned char b = img->pixels[i * 3 + 2];
        /* ITU-R BT.601 luma weights */
        int y = (299 * r + 587 * g + 114 * b + 500) / 1000;
        if (y > 255) y = 255;
        img->pixels[i * 3 + 0] = (unsigned char)y;
        img->pixels[i * 3 + 1] = (unsigned char)y;
        img->pixels[i * 3 + 2] = (unsigned char)y;
    }
}

static void filter_flip_vertical(bmp_image_t *img)
{
    size_t row_bytes = (size_t)img->width * 3u;
    unsigned char *tmp = malloc(row_bytes);
    if (!tmp) return;
    for (int y = 0; y < img->height / 2; y++) {
        unsigned char *a = img->pixels + (size_t)y * row_bytes;
        unsigned char *b = img->pixels + (size_t)(img->height - 1 - y) * row_bytes;
        memcpy(tmp, a, row_bytes);
        memcpy(a,   b, row_bytes);
        memcpy(b, tmp, row_bytes);
    }
    free(tmp);
}

static void filter_invert(bmp_image_t *img)
{
    size_t total = (size_t)img->width * (size_t)img->height * 3u;
    for (size_t i = 0; i < total; i++) img->pixels[i] = (unsigned char)(255 - img->pixels[i]);
}

static void filter_bright(bmp_image_t *img, int delta)
{
    size_t total = (size_t)img->width * (size_t)img->height * 3u;
    for (size_t i = 0; i < total; i++) {
        int v = img->pixels[i] + delta;
        if (v < 0) v = 0;
        if (v > 255) v = 255;
        img->pixels[i] = (unsigned char)v;
    }
}

/* ---- pattern generator (for testing) ---- */

static int make_pattern(const char *path, int w, int h)
{
    bmp_image_t img = { .width = w, .height = h, .pixels = malloc((size_t)w * (size_t)h * 3u) };
    if (!img.pixels) return -1;
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            unsigned char *p = img.pixels + ((size_t)y * (size_t)w + (size_t)x) * 3u;
            p[0] = (unsigned char)((x * 255) / (w - 1 > 0 ? w - 1 : 1)); /* R: x ramp */
            p[1] = (unsigned char)((y * 255) / (h - 1 > 0 ? h - 1 : 1)); /* G: y ramp */
            p[2] = (unsigned char)(((x + y) * 255) / (w + h - 2 > 0 ? w + h - 2 : 1)); /* B */
        }
    }
    int rc = bmp_write(path, &img);
    free(img.pixels);
    return rc;
}

/* ---- main ---- */

int main(int argc, char **argv)
{
    if (argc < 2) goto usage;

    if (strcmp(argv[1], "make_pattern") == 0) {
        if (argc != 5) goto usage;
        return make_pattern(argv[2], atoi(argv[3]), atoi(argv[4])) == 0 ? 0 : 2;
    }

    if (argc < 4) goto usage;
    const char *op  = argv[1];
    const char *in  = argv[2];
    const char *out = argv[3];

    bmp_image_t img = {0};
    if (bmp_read(in, &img) < 0) return 2;

    if (strcmp(op, "grayscale") == 0)     filter_grayscale(&img);
    else if (strcmp(op, "flip") == 0)     filter_flip_vertical(&img);
    else if (strcmp(op, "invert") == 0)   filter_invert(&img);
    else if (strcmp(op, "bright") == 0) {
        if (argc != 5) { free(img.pixels); goto usage; }
        int delta = atoi(argv[4]);
        if (delta < -255 || delta > 255) { fputs("bright delta out of range\n", stderr); free(img.pixels); return 2; }
        filter_bright(&img, delta);
    } else { free(img.pixels); goto usage; }

    int rc = bmp_write(out, &img);
    free(img.pixels);
    return rc == 0 ? 0 : 2;

usage:
    fputs(
        "usage: bmp <op> <in> <out> [delta]\n"
        "  op = grayscale | flip | invert | bright\n"
        "       bright requires <delta> in [-255..255]\n"
        "  bmp make_pattern <out> <w> <h>\n",
        stderr);
    return 1;
}
