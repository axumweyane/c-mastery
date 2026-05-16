# Lecture 11 — Notes

## BMP file layout

```
+--------+--------+--------+--------+
| BMP file header (14 bytes)          |
+--------+--------+--------+--------+
| BMP info header (40 bytes)          |
+--------+--------+--------+--------+
| pixel data (bottom-up, BGR, padded) |
+-------------------------------------+
```

For a 24-bit BMP:
- "BM" magic (`0x4D42`, little-endian) at offset 0
- file size at offset 2
- offset-to-pixel-data at offset 10
- width, height (signed 32-bit) at offsets 18, 22

**Height sign matters:**
- positive height → bottom-up storage (the most common BMP)
- negative height → top-down storage

Most BMP writers produce bottom-up. We read both correctly, but always
write bottom-up (the safe choice).

## Row padding

Each row's byte count is padded to a multiple of 4. For a 7-pixel-wide
24bpp BMP:

```
7 pixels * 3 bytes = 21 bytes raw row
padded to next multiple of 4 = 24 bytes
```

Forgetting to pad is the #1 BMP bug. Symptom: image is sheared on every
row.

## BGR vs RGB

In memory we use RGB (R first). In the file, BMP uses BGR (B first).
We swap on read and on write. The lecture's `bmp_mmap` variant cheats:
since grayscale and invert are symmetric across channels, the BGR-vs-RGB
distinction doesn't matter inside the pixel loop, so we don't bother
unpacking-repacking.

That trick **doesn't** work for filters that depend on channel
identity (e.g. "redden by 20"). For those, mmap+filter still needs the
explicit channel-aware loop.

## `#pragma pack` and why

The BMP file header is 14 bytes. Without packing, a C compiler is
allowed to insert padding to align fields. For example, `uint32_t size`
at offset 2 might be aligned to 4 — bumping it to offset 4 and breaking
the on-disk layout.

`#pragma pack(push, 1)` says "no padding". Our struct then matches the
file format byte-for-byte.

The portable alternative is to read each field by hand:
```c
fh.type = (uint16_t)(buf[0] | (buf[1] << 8));
fh.size = (uint32_t)(buf[2] | (buf[3] << 8) | (buf[4] << 16) | (buf[5] << 24));
```
That's UB-free and endian-aware. We use `#pragma pack` because we're on
little-endian x86_64 and the lecture is about file formats, not byte
juggling.

## mmap, in three lines

```c
int fd = open(path, O_RDWR);
struct stat st; fstat(fd, &st);
void *map = mmap(NULL, st.st_size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
```

After this, `map` points at the file's contents as if it were a buffer
the kernel will demand-page in (and write back on `msync` /
`munmap`). For large files this is dramatically faster than read/write
because:

1. No userspace buffer, no double-copy through libc.
2. The kernel page cache **is** your buffer.
3. The OS can do read-ahead and group flushes intelligently.

The flip side:
- Crashes mid-mutation can leave the file in a partially-updated state.
  (Atomic save = write to tmp file, `rename`.)
- mmap'd files can't grow easily; you have to `ftruncate` first.
- On 32-bit systems, address space pressure caps you to ~2 GB.

## When is mmap slower?

For one-shot transforms of small files (a few KB), the open/mmap/munmap
overhead beats out the I/O savings. The bench in `test.sh` doesn't go
big enough to show the speedup — try a multi-MB BMP to see it.

## Saturating arithmetic

The `bright` filter clamps each channel to `[0, 255]`. Without the
clamp, `127 + 200 = 327` overflows the byte to `71` — and your image
gets random dark spots where bright ones should be.

This is the same "saturating add" used in DSP / audio: `OP_PADDUSB`
(SSE2 `paddusb`) does it in hardware. GCC at `-O3` with vectors
sometimes lowers our clamp into `paddusb`-style SIMD; at `-O2` it
emits scalar branches.
