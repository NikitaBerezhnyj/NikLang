# Memory safety in NikLang

The goal: a NikLang programmer never thinks about memory. No `free`, no `delete`, no ownership annotations, no lifetimes,
no "who releases this". Memory errors that C allows must not be expressible, and the ones that remain (running out of
memory, runaway recursion) must be errors a program can catch, not a crash.

We will not match Rust's guarantees (no data races at compile time, no GC pauses). We trade those for a language where
the safety is invisible.

## What is already safe

| Hazard | Today |
| --- | --- |
| Out-of-bounds array, list and string access | checked, catchable `index N out of range` |
| Null dereference | checked, catchable `null reference` |
| Uninitialized memory | impossible: every value starts at its zero value |
| Pointer arithmetic, casts between types | not in the language |
| Use after free, double free | impossible: nothing is ever freed (this is the leak below) |
| Division by zero | checked, catchable |

## What is not safe yet

1. **Nothing is freed.** Every string, list and object stays until the program ends. A long-running program runs out of memory.
2. **Integer overflow wraps silently.**
3. **Deep recursion crashes** the process with a segmentation fault.
4. **Out of memory ends the program** with a message instead of a catchable error.
5. **`null` is a value of every class type**, so any object access can fail at run time.
6. **A global read before its declaration line has run** sees its zero value.
7. **`extern func`** can call any C function; C can break anything.

Each is assigned to a release in `ROADMAP.md`: 1 and 4 to v0.6.0; 2, 3, 5 and 6 to v0.7.0; 7 stays by design. Item 1 is the big one.

## Reclaiming memory: a tracing garbage collector

### The options and why we pick one

| Option | Cycles | Cost for the programmer | Cost for the compiler | Verdict |
| --- | --- | --- | --- | --- |
| Reference counting | leak (parent <-> child, doubly linked lists, observers) | none, but leaks surprise people | retain/release around every store, every scope exit, every temporary, and every early exit of our error-flag unwinding | rejected: cycles are the common case in object graphs, and the unwinding paths make it fragile |
| Ownership and borrowing (Rust) | no cycles possible | lifetimes and borrow rules in every signature | a borrow checker | rejected: this is exactly the fear we want to remove |
| Boehm GC as a dependency | collected | none | a third-party C library on three platforms | rejected: we would still need to understand and ship it |
| **Own mark-and-sweep GC in `rt.c`** | collected | none | small and contained in the runtime | **chosen** |

### How it works

The design leans on a decision made in v0.2.0: every heap value is allocated through one runtime function, `nl_alloc`.

- **Blocks.** Each allocation gets a small header: its size, a mark bit and one more bit: may this block contain
  references? `bytes` blocks (the text of a string, the data buffer of a list of numbers) are never scanned. `words`
  blocks (objects, the header of every list, the data buffer of a list of references) are scanned slot by slot. A list
  is two blocks, a header and a data buffer, and the header must be scanned or its buffer would be freed while in use.
- **Roots.** Three places hold references into the heap:
  - global variables: the compiler emits a table of their addresses;
  - the machine stack: scanned **conservatively** from the current stack pointer up to the base recorded at the start
    of `main`, after spilling registers with `setjmp`;
  - the pending error (`nl_error`); error messages made by the runtime go through `nl_alloc` too, so they are collected.
- **Conservative, non-moving.** A word on the stack or in a `words` block counts as a reference if it points inside a
  live block (interior pointers included, because generated code holds pointers to fields and elements). Blocks never
  move, so a stale integer that happens to look like an address only keeps a block alive a little longer, it never
  corrupts anything. This avoids stack maps and per-class pointer maps in the generated code entirely.
- **Collection.** Stop the world (the language is single-threaded), mark from the roots, sweep unmarked blocks.
- **When.** After the program has allocated as much as the live heap after the previous collection, with a floor of
  1 MiB. The heap therefore never grows past about twice what the program really needs.
- **What the programmer sees.** Nothing, apart from two intrinsics for tests and curiosity: `gc()` and `memoryUsed()`.

### The boundary with C

`extern func` takes and returns only `int`, `float` and `string`. A string passed to C is valid only for the duration of
the call (C must copy it to keep it), and a string coming back is copied into the heap. C code cannot hold NikLang
pointers. This is the one place where the guarantee ends, and it is documented as such. There is no `unsafe` keyword.

### Things that are not memory

Files and sockets are not released by the collector. `file.close()` is explicit and `try / finally` is the pattern; we do
not run finalizers, because when they run would be unpredictable.

### How we know it is right

- A stress mode (`NL_GC_STRESS=1`) collects at every allocation. Every golden test runs under it in CI.
- A leak test allocates ten million short-lived strings and objects in a loop and asserts a bounded heap.
- A cycle test builds and drops large cyclic structures.
- The runtime is built with AddressSanitizer in one CI job.

## The other holes

- **Integer overflow** becomes a catchable error (`integer overflow`) using LLVM's checked arithmetic intrinsics.
  Wrapping arithmetic can come back later as explicit named functions in `std/math`.
- **Stack overflow** becomes a catchable error: every function entry compares the stack pointer with a limit.
- **Out of memory** becomes a catchable error after one forced collection fails to free enough (v0.6.0, with the collector).
- **Null** becomes opt-in: `T?` is a value that may be null, `T` never is. Reading a `T?` requires `?.`, `??` or a check
  that the compiler can see. Together with definite initialization (a field or global must be set before it is read)
  this removes the `null reference` error from correctly typed code.
- **Concurrency** is not planned before 1.0. When it is, it will be share-nothing with message passing, so that data
  races cannot be written.
