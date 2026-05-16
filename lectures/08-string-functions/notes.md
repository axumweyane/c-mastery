# Lecture 08 — Notes

## The `strncpy` footgun

```c
char buf[4];
strncpy(buf, "abcdef", sizeof buf);
printf("%s\n", buf);   // <-- UB: buf has no NUL terminator!
```

POSIX `strncpy` does **not** NUL-terminate when the source is at least
as long as the buffer. It also **pads** the rest of the buffer with NULs
when the source is shorter. Both behaviours surprise people.

The right tool: BSD `strlcpy(dst, src, sizeof dst)` — always
NUL-terminates, returns the length that *would have* been written so you
can detect truncation:

```c
size_t n = strlcpy(buf, src, sizeof buf);
if (n >= sizeof buf) /* truncated */;
```

Linux glibc doesn't ship `strlcpy` (musl/BSD do). We provide one.

## Why `strtok` is one of the worst C APIs

```c
/* Plain strtok: */
char *tok = strtok(str,  delim);
while (tok) {
    tok = strtok(NULL, delim);  // <-- where did "NULL" come from?
}
```

It works because `strtok` keeps a **static internal pointer** between
calls. That's:
- not thread-safe
- not reentrant (calling strtok inside the loop body, on a different
  string, corrupts the outer iteration)
- not pipelineable (can't have two iterators going at once)

`strtok_r` adds the cursor as an explicit `**saveptr` argument — the
caller owns the iteration state, you can have a thousand of them
concurrently.

```c
char *save = NULL;
for (char *t = strtok_r(str,  delim, &save); t;
           t = strtok_r(NULL, delim, &save))
{
    process(t);
}
```

## UTF-8 is self-synchronising

Each byte's high bits tell you what it is:

| Byte           | Role                                              |
|----------------|---------------------------------------------------|
| `0xxxxxxx`     | ASCII, full code-point in one byte                |
| `10xxxxxx`     | **continuation** byte (mid-sequence)              |
| `110xxxxx`     | start of 2-byte sequence                          |
| `1110xxxx`     | start of 3-byte sequence                          |
| `11110xxx`     | start of 4-byte sequence                          |

To count code points you don't even need to decode — just count
non-continuation bytes:

```c
long cp = 0;
for (size_t i = 0; i < len; i++)
    if ((p[i] & 0xC0) != 0x80) cp++;
```

We do the full decode anyway, because we also need to detect:
- **overlong encodings** (`0xC0 0x80` claims to encode U+0000 — illegal)
- **surrogate code points** (U+D800..U+DFFF — illegal in UTF-8)
- **bytes > 0xF4** (would imply code points beyond U+10FFFF)

## Graphemes vs code points

"é" can be encoded two ways:

1. **Precomposed**: U+00E9 LATIN SMALL LETTER E WITH ACUTE (one code point)
2. **Decomposed**: U+0065 'e' + U+0301 COMBINING ACUTE ACCENT (two)

Visually identical, both render as "é", but `strlen` reports different
byte counts and a code-point counter reports different counts too.

What the user thinks of as "one character" is a **grapheme cluster**.
Proper grapheme counting requires Unicode data tables that change every
year — see `icu4c` or `utf8proc`. The challenge file does an
approximation by treating common combining-mark ranges as zero-width.

## Selftest vs fuzz: complementary

- **Selftest** is hand-curated: one test per invariant, easy to read.
- **Fuzzing** generates 200,000 random inputs and compares results
  against the libc reference. Catches edge cases (zero-length strings,
  haystack-equals-needle, etc.) that you'd never write a unit test for.

If you change one of the implementations and forget a case, the fuzz
run finds it within a few thousand rounds.
