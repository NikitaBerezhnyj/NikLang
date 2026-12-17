# NikLang: the road to 1.0

v0.2.0 to v0.3.0 are released; v0.4.0 (object-oriented programming) and v0.5.0 (enums, match, for-in, error objects) are
ready. Everything still missing is assigned to a release below. The order follows two rules: what other work depends on
comes first, and what is hardest or riskiest comes last. How memory will work is in [MEMORY.md](MEMORY.md).

## Done

- Toolchain, lexer, parser, semantic analysis, LLVM IR codegen, runtime
- `int`, `float`, `bool`, `string`, `char`; `var`, `const`; `if` / `elif` / `else`, `while`, `for`, `for-in`, `match`,
  `break`, `continue`; functions
- Strings with `+`, templates, `len`, `substring`, `indexOf`, `repeat`, `s[i]`, `<` `>` (all byte based for now)
- Arrays `int[3]`, lists `int[]`, nested, `len` / `push` / `pop`, bounds-checked indexing
- Errors: `throw` a string or an object, `try` / `catch` by type / `finally`, catchable runtime errors
- Classes, constructors, `new`, `extends`, `override`, `super`, interfaces, `public` / `protected` / `private`, `null`
- Enums
- Modules (`import` / `export`), `extern func`, `std/math`
- Builtins: `print`, `input`, `toInt`, `toFloat`, `toString`

## Release plan

Each release lists what it adds and why it sits where it does.

- **v0.6.0, text and memory.** Strings become real Unicode text, Cyrillic works everywhere (see "Text" below), and
  memory is reclaimed by a garbage collector (see [MEMORY.md](MEMORY.md)).
  - Text: UTF-8 validated strings, `char` as a code point, `len` and `s[i]` and `substring` in characters, `byteLen`,
    `\u{...}` escapes, Unicode-aware `toUpper` / `toLower`, string helpers (`split`, `join`, `trim`, `contains`,
    `startsWith`, `endsWith`, `replace`), non-ASCII paths and arguments in the compiler on Windows, Unicode identifiers.
  - Memory: a header on every block, roots, mark and sweep, `gc()` and `memoryUsed()`, catchable out-of-memory,
    the stress mode and leak tests in CI, an AddressSanitizer job.
  *Why together:* both change the layout of every heap block. A string gets a header (byte length, character length,
  ASCII flag) and every block gets a collector header; doing them in one release means the allocation paths in the
  runtime change once, and the stress mode then covers every later feature as it lands.
  *Why first:* the Cyrillic bug is the most visible one, and everything after it (collections, closures, files)
  allocates and is better written on top of a runtime that frees.
- **v0.7.0, safe values.** Null safety (`T?`, `?.`, `??`, flow-sensitive checks), definite initialization (fields and
  globals; this also removes the "global read before its line" hole), checked integer overflow, catchable stack
  overflow, printing objects through a `toString()` method.
  *Why now:* it settles the meaning of "a value" before generics and collections are built on top of it. A `map.get`
  that may find nothing should return `V?`. It is a breaking change: a class variable or field that may be `null` has to
  be written `T?`, so it comes before the language grows more code that depends on the old rule.
- **v0.8.0, language polish.** `match` as an expression, `static` members, abstract classes, interfaces that extend
  interfaces, several constructors, `final`, `import { a as b }`, `std/math` for `int`, a proper error for
  `for (x in notACollection)`.
  *Why now:* small, independent, each makes later library code nicer to write. Static members are needed for factories
  such as `Map.of(...)`.
- **v0.9.0, generics and collections.** Type parameters on functions, classes and interfaces (`class Box<T>`,
  `func first<T>(T[] xs) -> T`), compiled by monomorphization (one copy per used type), bounds written as interfaces
  (`T extends Comparable`). In the standard library: `Map<K, V>`, `Set<T>`, `sort`, `contains`, `indexOf` for lists.
  *Why now:* maps were waiting on parameterized types, and null safety from v0.7.0 gives them a clean `get`.
- **v0.10.0, function values.** Function types (`func(int) -> int`), lambdas `(x) => x * 2`, closures that capture
  variables, and the list operations built on them: `map`, `filter`, `reduce`, `forEach`, `sort(by)`.
  *Why after the collector:* a closure's captured variables must outlive the call that made it, which means heap
  environments; without a collector every closure would leak.
- **v0.11.0, standard library and I/O.** `std/io` (files, `close`, reading lines, writing), command-line arguments,
  environment, exit codes, `std/time`, `std/random`, `std/text`. Unicode normalization and grapheme-aware helpers if
  there is demand.
  *Why late:* it is breadth, not depth, it needs strings, errors, collections and the collector, and is best written
  once the language stops changing.
- **v0.12.0, tooling.** `niklang fmt`, `niklang test` with a test syntax, a language server (diagnostics, go to
  definition, hover), better diagnostics with source excerpts, macOS builds again when a runner is available.
  *Why late:* the language server needs the compiler's front end to be stable.
- **v1.0.0, stable.** Optimization pipeline (`-O2`) with benchmarks, fuzzing of the lexer, parser and runtime, a security
  review, the language specification frozen and written down, documentation, and a promise not to break programs.

## Not planned before 1.0

Threads and async (when they come they are share-nothing with message passing), a package manager and third-party
packages, enums that carry data (tagged unions), operator overloading, reflection, macros, user-visible `unsafe`.

## Text (proposed, to be confirmed before v0.6.0 starts)

- A string is always valid UTF-8. Input that is not valid (console, files, arguments) is repaired with U+FFFD at the
  boundary, so no later operation has to cope with broken text.
- `char` is a Unicode code point, not a byte: `'я'`, `'\u{044F}'`. Lists of `char` use four bytes per element.
- `len(s)`, `s[i]`, `substring`, `indexOf` count characters (code points). `byteLen(s)` counts bytes. `<` and `>`
  compare by code point, which for UTF-8 is the same as comparing bytes.
- Every string carries its byte length, its character length and an "ASCII only" flag, so `len` is O(1) always and
  `s[i]` is O(1) for ASCII text. For other text it walks from the last used position, so a loop over `s[0]`, `s[1]`, ...
  is still linear overall; `for (char c in s)` is the preferred form.
- A character here is a code point. A letter written as two code points (`е` plus a combining accent) counts as two;
  this is documented, and grapheme-aware helpers are a library matter (v0.11.0), not a language one.
- Source files are UTF-8 (a leading BOM is skipped). Identifiers may use any Unicode letter.
- On Windows the compiler reads its arguments and paths as UTF-16 and converts them to UTF-8 internally, starts clang
  and the linker without going through `cmd`, and the runtime reads and writes the console as UTF-16 converted to UTF-8.

## Arrays and lists (decided)

- `int[3] a = [1, 2, 3];` is a fixed-length array: the length is part of the type and cannot change.
- `int[] a = [1, 2, 3];` is a list that can grow with `push` and shrink with `pop`.
- `int[3] a;` holds three zeros, `int[] a;` is empty.
- `len`, `push` and `pop` are methods: `a.len()`, `a.push(x)`, `a.pop()`. Other built-ins stay plain functions: `print`, `substring(s, from, count)`.

## Classes (decided)

```
class Point {
    public float x;
    public float y;

    public func length() -> float { return sqrt(this.x * this.x + this.y * this.y); }
    public func moveBy(float dx) { this.x += dx; }
}

Point p = Point { x: 1, y: 2 };   // fields left out get their zero value
```

- Fields first or mixed with methods inside one block. Methods are called as `p.length()`; `this` is explicit.
- A class is a reference, like an array: `Point q = p;` shares the object. `==` compares references.
- Class variables and fields start as `null`; `null` is a literal comparable with `==` and `!=`. Reading a field or calling a
  method on `null` throws the catchable error `null reference`.
- Objects and `null` cannot be printed or put in a template yet (no text form).
- Keywords of v0.4.0: `var`, `extends`, `implements`, `override`, `super`, `interface`, `private`, `protected`, `public`, `new`, `constructor`.
- Every object starts with a hidden type-tag slot and `this` is the first hidden parameter of a method, so virtual calls
  can be added later without changing the layout.

## Modules and libraries (decided)

- A path starting with `./` or `../` is a file relative to the importing file; any other path is a library by name:

```
import { Point, distance } from "./geometry.nl";
import { sqrt, PI } from "std/math";
```

- Only `export func`, `export class`, `export interface`, `export enum`, `export const` and `export extern` can be imported. Variables cannot be exported.
- Statements are allowed at the top level only in the main file. An imported file may contain imports, declarations
  and variable or constant declarations; their initializers run at program start, imported files first. Import cycles
  are an error.
- All files are compiled into one program; names are prefixed with their file so equal names in different files do not
  clash. Names that are not exported stay private to the file.
- The standard library (`std/*.nl`) is written in NikLang, embedded in the compiler like the runtime, and reaches C
  through `extern func sqrt(float x) -> float;`. Built-ins such as `print` need no import.
- Third-party packages and a package manager are not planned for this release.
