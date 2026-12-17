# NikLang

## Goal

NikLang is a statically typed, compiled language with a garbage collector. It feels like C#, TypeScript and Python, not Rust. The compiler is C++20, emits LLVM IR as text, and builds executables with clang and a C compiler; the C runtime (`runtime/rt.c`) and the standard library (`lib/*.nl`) are embedded in the compiler binary.

v0.8.0 is complete: classes, structs, interfaces, enums, nullable types, errors, modules, UTF-8 text, the garbage collector. This round takes the language from 0.9.0 to 1.0.0 and ends with a documentation site and a promise not to break programs. The round is finished when `VERSION` is 1.0.0 on `dev`, every task in `docs/TODO.md` is done, the full test suite passes, and `website/` builds. The user merges `dev` into `main`, which publishes the release and the site.

Terms are in `docs/GLOSSARY.md`; hard-to-reverse decisions are in `docs/adr/`.

## Features

Each release is a group of features in `docs/TODO.md`. Decisions marked **(planned)** were made while planning this round and are the first place to look if behaviour surprises the user.

### v0.9.0, command line, generics and collections

- **Command line (planned).**
  - `niklang file.nl` builds in a temporary directory, runs, deletes the executable and exits with the program's exit code.
  - `niklang file.nl -o out.exe` builds without running. Options come after the file; `-o` in front of the file is a usage error.
  - `--emit-ir` prints the LLVM IR, `--check` type-checks without building, `-h` / `--help` prints usage and exits 0, `--version` / `-V` prints `niklang X.Y.Z`.
  - No arguments, an unknown option or a missing file: a one-line reason and a hint to use `--help` on stderr, exit code 2. A compile error exits 1.
  - The old `-t`, `-p`, `-c`, `-r` are gone. `--dump-tokens` and `--dump-ast` are development flags used by the golden tests; they are not in `--help`.
- **Bitwise operators and wrapping arithmetic (planned).** On `int`: `&`, `|`, `^`, `~`, `<<`, `>>` (arithmetic shift), the compound forms `&=`, `|=`, `^=`, `<<=`, `>>=`, and hexadecimal and binary literals `0xFF`, `0b1010`. Precedence from tight to loose: unary `- ! ~`, `* / %`, `+ -`, `<< >>`, `&`, `^`, `|`, `< > <= >=`, `== !=`, `&&`, `||`, `??`, assignment. Bitwise operators bind tighter than comparisons, as in Rust and Python and unlike C, so `a & b == c` means `(a & b) == c`. A shift count outside 0 to 63 throws the catchable error `shift count out of range`. A hexadecimal or binary literal is a bit pattern of up to 64 bits, so `0xFFFFFFFFFFFFFFFF` is `-1`; a decimal literal must fit in `int`. Ordinary `+ - *` still throw on overflow. Wrapping versions are methods on `int`: `wrappingAdd`, `wrappingSub`, `wrappingMul`, `wrappingNeg`, and `shiftRightUnsigned(n)`, `rotateLeft(n)`, `rotateRight(n)`, `bitCount()`. There is no `bool` bitwise form: `&&` and `||` only.
- **Generic functions.** `func first<T>(T[] xs) -> T`. Type arguments are inferred from the arguments, or written `empty<int>()`.
- **Generic types.** `class Box<T>`, `struct Pair<A, B>`, `interface Container<T>`, used as `Box<int>`, `new Box<int>(1)`, `Box<int> { value: 1 }`, `Box<int>?`. Type arguments of a type are always written. A generic may extend a generic (`class IntBox extends Box<int>`).
- **Bounds.** `T extends Comparable<T>`; one bound per parameter. Built-in interfaces, available without import: `Comparable<T>` (`compareTo(T other) -> int`), `Hashable<T>` (`hashCode() -> int`, `equals(T other) -> bool`) and `Stringable` (`toString() -> string`). `int`, `float`, `bool`, `char`, `string` and enums have these methods built in and satisfy the interfaces; classes and structs write `implements`. See ADR 0002.
- **The core library (planned, ADR 0004).** What Rust, Go, C#, Python and JavaScript ship as part of the language is built in here too: no import, nothing in `std/`. It is written in NikLang in `lib/core/` (one file per area), embedded in the compiler and always loaded. A declaration in the user's own file with the same name shadows the core one, as it can in all five of those languages, so existing programs keep working and new core names can be added without breaking them. Core files are not importable.
- **List methods (planned).** `xs.sort()` (in place, stable, elements must be `Comparable`), `xs.contains(x)`, `xs.indexOf(x)` (`-1` when absent). `contains` and `indexOf` use `==`, so classes compare by identity. They work on arrays and lists.
- **`Map` and `Set` (planned, built in).** `Map<K extends Hashable<K>, V>` with `put`, `get` (returns `V?`), `has`, `remove`, `len`, `clear`, `keys()`, `values()`, `entries()` (a list of `Entry<K, V>` structs); `Set<T extends Hashable<T>>` with `add`, `has`, `remove`, `len`, `clear`, `items()`. Iteration order is insertion order (it makes output deterministic). There are no collection literals and no `Map.of`.

### v0.10.0, function values

- Function types `func(int, string) -> bool`; `-> void` may be left out. A nullable function type is written with parentheses: `(func(int) -> int)?`. Named top-level functions are values. Methods are not values yet.
- Lambdas `(x) => x * 2`, `(int a, int b) => a + b`, `() => { print("hi"); }`. Parameter types come from the expected function type when there is one and must be written otherwise. Only the parenthesized form exists (planned).
- Closures capture variables by reference. See ADR 0003.
- Generic inference runs left to right: arguments before a lambda fix the type parameters the lambda's parameters need.
- List methods (planned): `xs.map(f)`, `xs.filter(f)`, `xs.reduce(initial, f)`, `xs.forEach(f)` and `xs.sortBy(compare)` where `compare` returns a negative, zero or positive `int`. The name is `sortBy`, not `sort(by)`, because methods are not overloaded.

### v0.11.0, text, files and the standard library

- `\u{044F}` escapes in strings and chars, `byteLen(s)`, Unicode-aware `toUpper` / `toLower` for one-to-one mappings in the Latin, Greek, Cyrillic and Armenian blocks (other characters are unchanged).
- String helpers `contains`, `startsWith`, `endsWith`, `trim`, `replace`, `split(separator)` and `join` in the same form as the existing `indexOf` and `repeat`. `split` with an empty separator splits into characters.
- `std/io` (a module, because files are the operating system's and not the language's): `readFile`, `writeFile`, `appendFile`, `exists`, `removeFile`, and `File` (`File.open(path, mode)` with mode `"r"`, `"w"` or `"a"`, `readLine() -> string?` returning `null` at the end, `readAll`, `write`, `writeLine`, `close`). Failures throw an `IoError` object with a `message`. Paths are UTF-8 and work with Cyrillic names on Windows.
- `std/os`: `args() -> string[]` (arguments of the program, given after `--` when run through `niklang file.nl -- a b`), `env(name) -> string?`, `exit(code)`. An uncaught error still exits with code 1. `exit` ends the program at once and does not run `finally` blocks.
- `std/time`: `nowMillis()`, `monotonicNanos()`, `sleep(ms)`.
- `std/random`: `Random` with `new Random(seed)`, `Random.create()` (seeded from the clock), `nextInt(max)`, `nextRange(low, high)`, `nextFloat()`, `nextBool()`, `shuffle(xs)`. The generator is xoshiro256** seeded through splitmix64, written in NikLang with the wrapping and bit operations; one seed gives the same sequence on every platform.
- Character methods (planned, built in, no `std/text`): `c.isLetter()`, `isDigit()`, `isWhitespace()`, `isUpper()`, `isLower()`, `codePoint() -> int`, and the built-in function `charFromCodePoint(n) -> char`. `char` classification covers ASCII, Latin, Greek, Cyrillic, Armenian and Unicode decimal digits and whitespace.

### v0.12.0, tooling

- Diagnostics show the source line and a caret under the column. The development flag `--plain-diagnostics` keeps the old one-line form; the golden tests use it.
- `niklang format <file-or-folder>...` rewrites files in place (`--check` lists files that would change and exits 1, `--stdout` prints). It is token based: it fixes indentation, spacing, brace style, blank lines (at most one in a row), trailing whitespace, the final newline and line endings, keeps comments, and wraps long parameter, argument and element lists. It never changes the syntax tree and formatting its own output changes nothing.
- Formatting options come from `.editorconfig` (planned: a standard file editors already read, no new file format). Used keys: `indent_style`, `indent_size`, `max_line_length`, `end_of_line`, `insert_final_newline`, `trim_trailing_whitespace`, and `niklang_brace_style` (`same_line`, the default, or `next_line`). The nearest `.editorconfig` going up from the file wins, `[*.nl]` and `[*]` sections apply, and `root = true` stops the search.
- Tests live in files named `*.test.nl` next to the code they test, and only there (planned). A test file imports what it tests and contains `test "name" { ... }` blocks; a `test` block in any other file is a compile error, a `*.test.nl` file cannot be imported, and `niklang file.test.nl` refuses to run it and points to `niklang test`. `niklang test <file-or-folder>...` runs the given test files and the `*.test.nl` files found in the given folders recursively (no argument: the current folder), so `niklang test tests/list.test.nl` runs one file. Finding no tests is not an error: it prints `0 passed, 0 failed` and exits 0. A path that does not exist, or a file that is not a `*.test.nl` file, is a usage error.
- `assert(condition)`, `assertEqual(expected, actual)`, `assertNotEqual(a, b)` and `fail(message)` are built in (no `std/test`); they throw a catchable `AssertionError` and can be used anywhere. A test passes when it ends without a thrown error. Output is `PASS name` or `FAIL name: message` and a summary; the exit code is 1 when any test failed. `--filter text` runs tests whose name contains the text. `test` is not a reserved word: it only starts a block at the top level of a test file when a string follows.

### v1.0.0, stable

- `-O0` to `-O3`; the default is `-O2`. The test suite also runs at the other levels and under `NL_GC_STRESS=1`. Benchmarks in `bench/` with `cmake --build build --target bench`.
- A mutation fuzzer for the lexer, parser, checker and generated programs, run in the sanitizer CI job; every crash it finds is fixed.
- Running out of memory is a catchable error (`out of memory`) instead of ending the program. This was left open in v0.7.0 and is assigned here (planned).
- A security review of the driver, runtime and file API, written up in `SECURITY.md`.
- The grammar, reserved words and built-ins audited against the compiler, then frozen.
- A documentation site, Astro with the Starlight theme, in `website/`, deployed to GitHub Pages by `.github/workflows/docs.yml` on pushes to `main`: getting started, language reference, standard library reference, tools, grammar, the compatibility promise. Code samples in it are checked by the compiler.
- Compatibility promise: a program that compiles and runs on 1.x keeps doing so on every later 1.y. The syntax, the semantics, the documented standard library and the documented command line are covered; error message wording, development flags and the `-O` output are not.
- macOS release builds in a separate job that cannot block a release.

## Language design (decided)

These were settled before this round and stay as they are.

- **The model is C#, TypeScript and Python.** A practice from another language is taken only when it is as convenient to write. Ownership and lifetimes are not taken: the collector replaces them.
- **`null` is opt-in and checked.** `T` never holds `null`; reading a `T?` needs `?.`, `??` or a check the compiler sees.
- **No `Option<T>`, no `Result<T, E>`.** `T?` plays `Option`; errors go through `throw` and `catch`. Where failure is expected (parsing a number), return a `T?`.
- **Variables are mutable by default**; `const` is written where wanted.
- **`switch` has `case` and `default` and no fall-through.** An enum switch without `default` names every value.
- **Classes are references, structs are values.** `Point q = p;` shares an object for a class and copies for a struct. A struct is never `null` unless written `Point?`, has fields, methods, constructors and may implement interfaces, cannot extend or be extended, and its `==` compares field by field.
- **Arrays and lists.** `int[3]` has a fixed length that is part of the type; `int[]` grows with `push` and shrinks with `pop`; `len`, `push` and `pop` are methods. `int[3] a;` holds zeros, `int[] a;` is empty. An array or list is a reference.
- **Classes.** Members are private unless `public` or `protected`. `this` is explicit. An object prints through its own `public func toString() -> string`; without it printing is a compile error. A class without a constructor is built with a literal `Point { x: 1 }` (omitted fields get the zero value); a class with a constructor is built with `new`.
- **Modules.** A path starting with `./` or `../` is a file relative to the importing file; any other path is a library (`std/math`). Only `export`ed `func`, `class`, `struct`, `interface`, `enum`, `const` and `extern` can be imported; variables cannot. Statements are allowed at the top level of the main file only. Initializers of imported files run first, import cycles are an error, and every file is compiled into one program with names prefixed by file.
- **Text.** A string is always valid UTF-8; input that is not is repaired with U+FFFD at the boundary. `char` is a code point. `len`, `s[i]`, `substring` and `indexOf` count characters, `byteLen` counts bytes. `<` and `>` compare by code point. `len` and `s[i]` walk the text, so they are O(n); a cached length is worth adding only when a program is slow because of it. Identifiers may use any non-ASCII character. On Windows arguments and paths are converted between UTF-16 and UTF-8 at the boundary.
- **Memory.** See ADR 0001. Integer overflow, stack overflow, null reference, index out of range and division by zero are catchable errors.

## Out of scope

- Before 1.0: enums that carry data (to be reconsidered with a JSON library, which is not planned), threads and async, a package manager and third-party packages, operator overloading, reflection, macros, `unsafe`, a linter, Unicode normalization and grapheme-aware helpers, collection literals, `Map.of`, unsigned integer types and `>>>`.
- The language server and diagnostics in the VS Code extension: v1.1.0 or later. The VS Code extension (snippets and highlighting) lives in its own repository.
- Left over from v0.7.0 and v0.8.0 and not planned: narrowing of fields and list elements, `Type?` in `switch`, calling one constructor from another, static access without the class name inside the class, a struct in a `switch` pattern, comparing two `Point?` by value, function overloading, methods as function values.

## Technical decisions

- Pipeline: `lexer -> parser -> sema -> codegen -> clang`. `loader` resolves imports, `toolchain` calls clang and the C compiler.
- Tests are CTest golden tests registered in `CMakeLists.txt` with `add_golden_test(name input flag expected)`. A test of a feature goes in the `stress_*` list as well when it allocates.
- **Language or library (planned, ADR 0004).** If Rust, Go, C#, Python and JavaScript provide it as part of the language, it is built in: compiler, runtime or the core library, no import. `std/` holds only what is not the language: the operating system, files, time, random numbers, math (kept as a module because it is released and imports of it must keep working), and later things such as an HTTP server or database access.
- The documentation site is the only part that needs Node (22 or newer). The compiler stays free of third-party dependencies.
- Every task is committed on a feature branch and merged into `dev`; `main` changes only when the user merges it.
- Docs are English. There are no top-level documents besides `README.md`, `AGENTS.md`, `CLAUDE.md`, `CONTRIBUTING.md`, `SECURITY.md`, `CODE_OF_CONDUCT.md` and `LICENSE`.

## Current state

- v0.8.0 is complete on `dev` (`VERSION` is 0.8.0); all 141 tests pass on Windows.
- `docs/grammar.txt` is the only description of the language. It is detailed but partly outdated (it says strings are byte sequences, and it points to `docs/ROADMAP.md` for modules). The audit task in v1.0.0 fixes it.
- `README.md` repeats a lot of the language tour and documents the old flags; it is shortened in v1.0.0.
- `CONTRIBUTING.md` is generic fork instructions without any project rules.
