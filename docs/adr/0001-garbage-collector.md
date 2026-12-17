# Memory is reclaimed by our own conservative mark-and-sweep collector

A NikLang programmer never frees memory and never writes ownership or lifetime annotations. The runtime (`runtime/rt.c`) keeps a header on every block allocated through `nl_alloc` and reclaims what nothing can reach. The collector is non-moving and scans the machine stack conservatively (interior pointers count), so generated code needs no stack maps and no per-class pointer maps.

## Considered Options

| Option | Why not |
| --- | --- |
| Reference counting | leaks cycles, which are the common case in object graphs, and retain/release must be emitted around every store, scope exit, temporary and early exit of the error unwinding |
| Ownership and borrowing (Rust) | puts lifetimes in every signature, which is the burden this language exists to remove |
| Boehm GC | a third-party C library to ship on three platforms that we would still have to understand |

## Consequences

- Roots are the global table, the machine stack (scanned from the stack pointer to the base, registers spilled with `setjmp`) and the pending error. A stale integer that looks like an address keeps a block alive a little longer and never corrupts anything.
- `bytes` blocks (string text, buffers of numbers) are never scanned; `words` blocks (objects, list headers, buffers of references) are scanned slot by slot.
- A collection runs after the program allocates as much as the live heap after the previous one, with a floor of 1 MiB. The language is single-threaded, so the world is stopped.
- Files and sockets are not released by the collector: `close()` is explicit and `try / finally` is the pattern. No finalizers, because when they run would be unpredictable.
- `extern func` takes and returns only `int`, `float` and `string`. A string passed to C is valid only for the call; a returned string is copied into the heap. C code cannot hold NikLang pointers. This is the one place where memory safety ends, and there is no `unsafe` keyword.
- `NL_GC_STRESS=1` collects at every allocation. Every run test that allocates must also appear in the `stress_*` list in `CMakeLists.txt`.
- Concurrency, if it ever comes, is share-nothing with message passing, so the collector can stay stop-the-world.
