# NikLang: what a 1.0 needs

Stages 0-4 (toolchain, lexer, parser, sema, codegen) are done, and v0.2.0 (strings, arrays, lists) is ready. Order below is a suggestion.

## Core, already planned

- [x] Semantic analysis: scopes, types, int -> float widening, builtins (stage 3)
- [x] LLVM IR codegen and runtime (stage 4)
- [x] break / continue
- [ ] `const`

## Builtins

- `print(a, b, ...)`: any number of arguments of any built-in type, compiler intrinsic
- `input() -> string`, `toInt(string)`, `toFloat(string)`, `toString(any)`
- A failed conversion throws a catchable error

## Needed to write real programs

- [x] Strings: `+`, `+=`, template literals, `len`, `substring`, `indexOf`, `repeat`
- [x] Strings: read-only indexing `s[i]` (a byte)
- [x] Strings: ordering comparison `<` `>` (byte order)
- [ ] Strings: Unicode-aware length and indexing (`len` and `s[i]` work on bytes today)
- [x] Arrays and lists: `int[3]`, `int[]`, nested, `len`, `push`, `pop`, bounds-checked indexing
- [ ] Maps (need types with parameters first); memory is never freed yet (reference counting later)
- [ ] Type inference for locals (`let x = 5;`)
- [x] Errors: `throw` a string, `try` / `catch (string e)` / `finally`; runtime errors are catchable
- [ ] Error values richer than a string (a type with fields, once structs exist); several `catch` clauses by type
- [ ] structs, then `impl` methods, enums, `match`
- [ ] Modules: `import` / `export`, several files per build
- [ ] Standard library: math, file I/O, command-line arguments
- [ ] Function values / lambdas

## Decide before strings and arrays

- Memory management for heap values: start with never freeing, then reference counting or ownership
- Integer overflow and division by zero behaviour
- A function called before a global's declaration line runs sees its zero value; keep that, or add a definite-assignment check

## Later

- Generics, interfaces (`trait`), optional values (null safety), string interpolation, LSP

## Release plan

- **v0.2.0, data (done).** `break`/`continue` (done), memory strategy for heap values (allocate through one runtime
  function and never free), strings (`+`, `len`, `s[i]`, comparison, `substring`, `indexOf`), arrays and lists,
  bounds-checked indexing with a readable runtime error. Released when all of that works on the three platforms.
- **v0.3.0, errors.** `try` / `catch` / `finally`, catchable runtime errors.
- **v0.4.0, structure.** `struct`, `impl` methods, modules (`import` / `export`).
- Maps wait until the language has a way to write types with parameters.

## Arrays and lists (decided)

- `int[3] a = [1, 2, 3];` is a fixed-length array: the length is part of the type and cannot change.
- `int[] a = [1, 2, 3];` is a list that can grow with `push` and shrink with `pop`.
- `int[3] a;` holds three zeros, `int[] a;` is empty.
- `len`, `push` and `pop` are methods: `a.len()`, `a.push(x)`, `a.pop()`. Other built-ins stay plain functions: `print`, `substring(s, from, count)`.
