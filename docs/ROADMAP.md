# NikLang: the road to 1.0

v0.2.0 to v0.7.0 are released and v0.8.0 (language polish) is ready. Everything still missing is assigned to a release below. The order follows two rules: what other work depends on
comes first, and what is hardest or riskiest comes last. How memory will work is in [MEMORY.md](MEMORY.md).

## Done

- Toolchain, lexer, parser, semantic analysis, LLVM IR codegen, runtime
- `int`, `float`, `bool`, `string`, `char`; `var`, `const`; `if` / `elif` / `else`, `while`, `for`, `for-in`, `switch`,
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

- **v0.6.0, text and memory** (done). Strings are Unicode text and Cyrillic works everywhere (see "Text" below), and
  memory is reclaimed by a garbage collector (see [MEMORY.md](MEMORY.md)).
  - Text, done: `char` is a code point, `len`, `s[i]`, `substring` and `indexOf` count characters, Unicode identifiers,
    UTF-8 repair of console and stdin input, Cyrillic paths, arguments and temp directories in the compiler on Windows.
  - Memory, done: mark and sweep with a conservative stack scan, `gc()` and `memoryUsed()`, the `NL_GC_STRESS=1` mode
    and a stress copy of the main tests in CI.
  - Moved on: `byteLen`, `\u{...}` escapes, Unicode-aware `toUpper` / `toLower` and the string helpers (`split`, `join`,
    `trim`, `contains`, `startsWith`, `endsWith`, `replace`) go to v0.11.0 with the rest of the library. A catchable
    out-of-memory and an AddressSanitizer CI job go to v0.7.0 with the other catchable runtime errors.
  _Why together:_ the Cyrillic bug was the most visible one, and everything after it (collections, closures, files)
  allocates and is better written on top of a runtime that frees.
- **v0.7.0, safe values** (done). Nullable types `T?` for every type including `int?`, with `?.`, `??` and variables
  narrowed by `!= null` checks; a global read before its line has run is a catchable error; integer overflow, stack
  overflow and oversized allocations are catchable errors; objects print through `toString()`; an AddressSanitizer CI
  job. It was a breaking change: a class variable or field that may be `null` has to be written `T?`.
  - Not done: a catchable out-of-memory (the program still ends with a message, no memory is corrupted), narrowing of
    fields and list elements (copy them into a variable), `Type?` in `switch`.
  _Why now:_ it settles the meaning of "a value" before generics and collections are built on top of it. A `map.get`
  that may find nothing should return `V?`.
- **v0.8.0, language polish** (done). `struct` value types (see "Structs" below), `switch` as an expression, `static`
  fields and methods, abstract classes, interfaces that extend interfaces, several constructors chosen by argument
  types, `final` classes, methods and fields, `import { a as b }`, `absInt` / `minInt` / `maxInt` / `sign` / `powInt`
  in `std/math`, a proper error for `for (x in notACollection)`. `abstract`, `final`, `static` and `struct` became
  reserved words, so a program that used them as names has to rename them.
  - Not done: calling one constructor from another, static access without the class name inside the class, a struct
    in a `switch` pattern, comparing two `Point?` by value (they compare by identity), a static field read before its
    class declaration has run gives zero instead of an error, `std/math` int functions share the float names once
    functions can be overloaded.
  _Why now:_ small and independent of the rest, and each makes later library code nicer to write. Static members are
  needed for factories such as `Map.of(...)`. `struct` comes before collections so that `Map` and `List` can store
  small values without a heap block per entry.
- **v0.9.0, generics and collections.** Type parameters on functions, classes and interfaces (`class Box<T>`,
  `func first<T>(T[] xs) -> T`), compiled by monomorphization (one copy per used type), bounds written as interfaces
  (`T extends Comparable`). In the standard library: `Map<K, V>`, `Set<T>`, `sort`, `contains`, `indexOf` for lists.
  _Why now:_ maps were waiting on parameterized types, and null safety from v0.7.0 gives them a clean `get`.
- **v0.10.0, function values.** Function types (`func(int) -> int`), lambdas `(x) => x * 2`, closures that capture
  variables, and the list operations built on them: `map`, `filter`, `reduce`, `forEach`, `sort(by)`.
  _Why after the collector:_ a closure's captured variables must outlive the call that made it, which means heap
  environments; without a collector every closure would leak.
- **v0.11.0, standard library and I/O.** `std/io` (files, `close`, reading lines, writing), command-line arguments,
  environment, exit codes, `std/time`, `std/random`, `std/text`. Unicode normalization and grapheme-aware helpers if
  there is demand.
  _Why late:_ it is breadth, not depth, it needs strings, errors, collections and the collector, and is best written
  once the language stops changing.
- **v0.12.0, tooling.** `niklang fmt`, `niklang test` with a test syntax, a language server (diagnostics, go to
  definition, hover), better diagnostics with source excerpts, macOS builds again when a runner is available.
  _Why late:_ the language server needs the compiler's front end to be stable.
- **v1.0.0, stable.** Optimization pipeline (`-O2`) with benchmarks, fuzzing of the lexer, parser and runtime, a security
  review, the language specification frozen and written down, documentation, and a promise not to break programs.

## Decisions

- **The model is C#, TypeScript and Python**, not Rust. A practice from another language is taken only when it is just as
  convenient to write. Rust's ownership, borrowing and lifetimes are deliberately not taken: the collector replaces them.
- **`null` stays.** It will be opt-in and checked (`T?`), because real programs, such as an HTTP server reading
  optional headers or JSON `null`, need a value that may be absent. `T` never holds `null`; reading a `T?` needs
  `?.`, `??` or a check the compiler can see (v0.7.0).
- **No `Option<T>` and no `Result<T, E>`.** `T?` does what `Option` does, and errors go through `throw` and `catch`. A
  second way of reporting failure would only split libraries in two. Where failure is expected (parsing a number),
  return a `T?`.
- **Variables are mutable by default.** `const` is written where wanted. Nothing becomes `const` implicitly.
- **`switch` has `case` and `default`, no fall-through.** An enum switch without `default` must list every name.
- **Enums that carry data are postponed**, not refused. They are the natural type for a JSON value and will be reconsidered
  when the standard library gets JSON (v0.11.0).
- **Classes are references, structs are values** (v0.8.0), as in C#.

## Structs (v0.8.0)

A class variable holds a reference to an object on the heap: `Point q = p;` makes `q` and `p` the same object. A struct
variable holds the value itself.

```
struct Point {
    public float x;
    public float y;

    public func length() -> float { return sqrt(this.x * this.x + this.y * this.y); }
}

Point p = Point { x: 1, y: 2 };
Point q = p;       // a copy
q.x = 100;         // p.x is still 1
```

- Assignment, passing as an argument and returning make a copy. A change made inside a function is not seen by the caller.
- A struct is stored where it is declared: in a local, in a field, or **inline in an array or list**, so `Point[1000]` is
  one block of memory and not a thousand objects with a pointer to each. This is the speed benefit, and the collector has
  less to do.
- A struct is never `null`. When it may be absent it is written `Point?`, which is a heap copy of the struct.
- Each struct starts with an 8-byte type tag like an object does, so a copy on the heap can be used through an interface.
- A struct has fields, methods and constructors (`new Point(1, 2)` as for classes) and may implement interfaces. It
  cannot extend another type or be extended.
- `==` and `!=` compare field by field. The fields of a struct may be numbers, strings, enums, other structs or
  references to classes.
- A method that changes `this` changes the variable it was called on, as in C#.
- Structs are meant for small data (points, colours, money, dates). Large objects with behaviour stay classes.

## Not planned before 1.0

Enums that carry data (see Decisions), threads and async (when they come they are share-nothing with message passing), a package manager and third-party
packages, operator overloading, reflection, macros, user-visible `unsafe`.

## Text (v0.6.0)

- A string is always valid UTF-8. Input that is not valid (console, files, arguments) is repaired with U+FFFD at the
  boundary, so no later operation has to cope with broken text.
- `char` is a Unicode code point, not a byte: `'я'`. Lists of `char` use four bytes per element. (`\u{044F}` escapes and
  `byteLen` are not done yet, see v0.11.0.)
- `len(s)`, `s[i]`, `substring`, `indexOf` count characters (code points). `byteLen(s)` counts bytes. `<` and `>`
  compare by code point, which for UTF-8 is the same as comparing bytes.
- A string is a plain zero-terminated UTF-8 array, so `len` and `s[i]` walk the text: O(n). A loop over `s[0]`, `s[1]`,
  ... is quadratic on long strings. A cached length and an "ASCII only" flag in the block header would make them O(1);
  it is worth adding when a program is slow because of it.
- A character here is a code point. A letter written as two code points (`е` plus a combining accent) counts as two;
  this is documented, and grapheme-aware helpers are a library matter (v0.11.0), not a language one.
- Source files are UTF-8 (a leading BOM is skipped). Identifiers may use any non-ASCII character (the lexer does not check that it is a letter).
- On Windows the compiler reads its arguments and paths as UTF-16 and converts them to UTF-8 internally; the build
  runs in a temporary directory under ASCII file names (its short name when the user name is Cyrillic), and the runtime
  reads the console with `ReadConsoleW`. `input()` from a real console is the one path no automated test covers.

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
- A class value is never `null` unless its type is written `Point?`. Class variables must be given a value, fields must
  be listed in a class literal or set in every constructor. The runtime still checks every access and throws the
  catchable error `null reference` if the type rules were ever bypassed.
- An object is printed through its own `public func toString() -> string`; without it, printing is a compile error.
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
