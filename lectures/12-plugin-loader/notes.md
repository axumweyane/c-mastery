# Lecture 12 — Notes

## The four steps of dlopen

```c
void *h = dlopen("plugin.so", RTLD_NOW | RTLD_LOCAL);   // 1) load
plugin_iface_t *iface = dlsym(h, "plugin_iface");       // 2) look up
if (iface->abi_version != PLUGIN_ABI_VERSION) ...        // 3) sanity-check
iface->run(argc, argv);                                  // 4) call
dlclose(h);                                              // 5) unload
```

`dlopen` returns an opaque handle. `dlsym` resolves a symbol name in
that handle and returns a `void *` (which you cast to the appropriate
type). Always check `dlerror()` after both calls — they return NULL on
failure as well as on "found but the symbol is NULL".

## Flags that matter

| Flag           | Meaning                                                  |
|----------------|----------------------------------------------------------|
| `RTLD_NOW`     | Resolve **all** symbols at load time. Fail loudly, fast. |
| `RTLD_LAZY`    | Resolve symbols on first use. Hides errors, faster load. |
| `RTLD_LOCAL`   | Plugin's symbols **don't** pollute the global namespace. |
| `RTLD_GLOBAL`  | Plugin's symbols **do** join the global pool. Plugins can refer to each other; also they can clash. |

We use `RTLD_NOW | RTLD_LOCAL` — catch errors early, keep plugins
isolated. This is the safe default; only flip flags for very specific
reasons.

## ABI versioning

Every plugin exports an integer that the host checks before calling
anything. Plugins built against an older header have a different
number; the host refuses to load them.

This is the single most important pattern in plugin design. Without it,
"hello.so" built for v1 will happily get loaded by v2 host, call into
v2's struct layout, and either crash or — worse — silently misbehave.

If you need richer compatibility, version individual functions instead:

```c
typedef struct {
    int abi_version;        /* still required */
    void (*plugin_v1_run)(int, char**);
    void (*plugin_v2_run)(int, char**, FILE*);  /* added in v2 */
} plugin_iface_t;
```

A v1 plugin sets `plugin_v2_run = NULL` and the host falls back.

## Why `-rdynamic`?

By default, an executable's exported symbols aren't available for
dynamic resolution. `-rdynamic` flips that: now a plugin can call back
into the host's `log_message()` or whatever helpers we expose. The
plugin links against nothing but it can still resolve host symbols at
runtime, because they're in `RTLD_DEFAULT`.

Without `-rdynamic`, the plugin would have to bundle its own copy of
any utility it wants — defeating the purpose of plugins.

## Security: don't dlopen untrusted code

`dlopen` runs the constructor (`__attribute__((constructor))`)
**before** you get a chance to inspect anything. By that point the
plugin can already exec anything, open files, send packets — there's
no sandbox.

In production:
- Whitelist plugins by SHA-256.
- Run them in a sandbox (seccomp, namespaces).
- Or use a real interpreter (Lua, WebAssembly) where you control the
  capabilities surface.

## Valgrind and dlopen

`dlopen`'d libraries are unloaded on `dlclose`, but the dynamic linker
caches some bookkeeping that valgrind sees as "still reachable". This
is not a leak you can fix — it's how glibc's `ld-linux.so` works. Our
Makefile filters for `--errors-for-leak-kinds=definite` (just real
leaks) to avoid the noise.

## Chain pipeline gotcha

The challenge's `host_chain` captures each plugin's stdout, splits on
whitespace, and feeds the tokens as the next plugin's argv. Note this
**loses information**: if one plugin emitted multi-word output that
should be treated as one argument, splitting on whitespace mangles it.

A more robust pipeline would use a token format (JSON lines, NUL
separators) — but that's how real Unix pipes work too: `echo "hello
world" | xargs touch` creates **two** files, not one. The lecture's
chain inherits that simplicity.
