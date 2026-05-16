# Lecture 14 — Notes

## The three names of a Linux shared library

```
$ ls -l build/
-rw-rw-r-- libnumtools.a
lrwxrwxrwx libnumtools.so -> libnumtools.so.1
lrwxrwxrwx libnumtools.so.1 -> libnumtools.so.1.0.0
-rwxrwxr-x libnumtools.so.1.0.0
```

| File                       | Role                                                          |
|----------------------------|---------------------------------------------------------------|
| `libnumtools.so.1.0.0`     | the **actual binary**                                         |
| `libnumtools.so.1`         | the **SONAME** — embedded in consumers' ELF; resolved at runtime |
| `libnumtools.so`           | the **linker name** — used by `-lnumtools` at compile time    |

The SONAME is the trick. Look at what's recorded in the binary:

```
$ readelf -d build/example_shared | grep NEEDED
 0x0000000000000001 (NEEDED)  Shared library: [libnumtools.so.1]
```

NOT `libnumtools.so.1.0.0`. So when you ship a bugfix as
`libnumtools.so.1.0.1`, the loader still finds it (because we update
the symlink). Bumping to `libnumtools.so.2` doesn't break v1 consumers.

## Why a separate PIC build for the `.so`?

Shared libraries on x86_64 require **position-independent code** (PIC)
— their .text section must work no matter where the loader maps them
in memory. PIC adds an extra indirection on global access (the
Procedure Linkage Table). For a static library, you don't pay that
cost.

So we build `numtools.o` (non-PIC) for the `.a`, and `numtools.pic.o`
(with `-fPIC`) for the `.so`. The `.c` source is identical.

You CAN build everything with `-fPIC` and use those objects for both
the `.a` and `.so` — most distros do this for simplicity. Saves a
recompile at the cost of a few percent runtime.

## `-Wl,-soname,X` — telling the linker what SONAME to embed

```
ld -shared -Wl,-soname,libnumtools.so.1 -o libnumtools.so.1.0.0 numtools.pic.o
```

Without `-Wl,-soname`, the SONAME defaults to whatever the output
filename is (`libnumtools.so.1.0.0`), and you've lost the versioning
flexibility.

## Why rpath?

When you link the example with `-lnumtools` and run it, the dynamic
loader needs to find `libnumtools.so.1`. It searches:

1. `LD_LIBRARY_PATH` (env var; great for development, terrible in prod)
2. `RPATH` (compiled into the binary, deprecated but still works)
3. `RUNPATH` (compiled into the binary, modern equivalent)
4. `/etc/ld.so.cache` (populated by `ldconfig`)
5. `/lib`, `/usr/lib`

We pass `-Wl,-rpath,'$ORIGIN'` so the binary records "look in my own
directory". `$ORIGIN` is expanded by the loader at runtime to the
directory containing the binary. That way `./build/example_shared`
finds `./build/libnumtools.so.1` without needing `LD_LIBRARY_PATH`.

For installation, the same trick with `-Wl,-rpath,$(libdir)` works.

## pkg-config

```
$ pkg-config --cflags --libs numtools
-I/usr/local/include -L/usr/local/lib -lnumtools
```

The `.pc` file is just a plain-text template:

```
prefix=/usr/local
libdir=${prefix}/lib
includedir=${prefix}/include

Name: numtools
Description: ...
Version: 1.0.0
Libs: -L${libdir} -lnumtools
Cflags: -I${includedir}
```

Consumers don't have to hardcode `/usr/local`. They run `pkg-config
--cflags --libs numtools` and let it figure out paths. This is what
GTK, GLib, OpenSSL, libcurl all use.

## CMake equivalent — same artifacts, different build system

`cmake/CMakeLists.txt` produces identical outputs:

```cmake
add_library(numtools_shared SHARED ../src/numtools.c)
set_target_properties(numtools_shared PROPERTIES
    VERSION   ${PROJECT_VERSION}     # 1.0.0
    SOVERSION ${PROJECT_VERSION_MAJOR} # 1
)
```

CMake handles the symlinks and SONAME automatically. For a 1-file
library the Makefile is shorter; for a 100-file project CMake's
target-based abstraction wins.

## Take-home: a library is **discipline**, not just a binary

The same `.c` file becomes a library by adding:

1. A versioned public header
2. ABI-stability discipline (don't break struct layouts in patch releases)
3. SONAME-based versioning so distros can ship security fixes
4. pkg-config metadata so consumers don't need build-system-specific glue
5. Documentation of what's stable vs internal

We did 1, 3, and 4. The other two are cultural, not technical.
