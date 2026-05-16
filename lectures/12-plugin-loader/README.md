# Lecture 12 — Plugin Loader (dlopen-based)

## Goal

Build a host program that **discovers and loads plugins at runtime**.
The host doesn't know which plugins exist at compile time — it scans a
directory for `.so` files, calls `dlopen(3)` on each, and looks up a
well-known symbol.

This is how:
- Apache modules work (`mod_*.so`)
- Python C extensions work (`_module.so`)
- Lua's `require()` works
- Most game engines hot-reload scripts
- Database extensions (PostgreSQL `CREATE EXTENSION`) work

## The plugin ABI

Every plugin must export a `plugin_iface_t` struct named `plugin_iface`:

```c
typedef struct {
    int                   abi_version;   /* must equal PLUGIN_ABI_VERSION */
    const char           *name;
    const char           *description;
    int (*run)(int argc, char **argv);
} plugin_iface_t;
```

The host loads it via `dlsym(handle, "plugin_iface")` and checks the
ABI version before calling anything.

## Recommended viewing

- **Jacob Sorber — "dlopen and runtime loading in C"**
  <https://www.youtube.com/watch?v=NK3sgz2RWmI>
- **dlopen(3) man page** — short, read it.

## Files

| File                     | Role                                           |
|--------------------------|------------------------------------------------|
| `plugin_iface.h`         | The ABI struct + version constant              |
| `host.c`                 | Scans `plugins/`, lists or runs plugins        |
| `challenge.c`            | `host_chain` — runs the same input through ALL plugins as a pipeline |
| `plugins/upper.c`        | uppercases its argv input                      |
| `plugins/reverse.c`      | reverses each argv string                      |
| `plugins/word_count.c`   | reports word/byte counts                       |
| `Makefile`               | builds host + each plugin as `.so`             |
| `test.sh`                | discovery + dispatch + ABI mismatch detection  |
| `notes.md`               | `dlopen` semantics, versioning, security notes |

## Usage

```bash
./host --list
  upper       Uppercase its argv input
  reverse     Reverse each argv string
  word_count  Word/byte stats on argv

./host run upper hello world
HELLO WORLD

./host run reverse hello world
olleh dlrow

./host run word_count hello world
words=2  bytes=11
```

## Build / test

```bash
make
./test.sh
```
