# NikLang: what a 1.0 needs

Stages 0-4 (toolchain, lexer, parser, sema, codegen) are done, v0.2.0 (strings, arrays, lists) and v0.3.0 (errors, const, classes, modules) are released and v0.4.0 (object-oriented programming) is ready. Order below is a suggestion.

## Core, already planned

- [x] Semantic analysis: scopes, types, int -> float widening, builtins (stage 3)
- [x] LLVM IR codegen and runtime (stage 4)
- [x] break / continue
- [x] `const`: a variable that cannot be assigned again (shallow: the contents of a const list can still change)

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
- [x] Type inference for locals: `var x = 5;` (needs a value; `var p = null;` is an error)
- [x] Errors: `throw` a string, `try` / `catch (string e)` / `finally`; runtime errors are catchable
- [ ] Error values richer than a string: an `Error` class with fields, `throw` any object, several `catch` clauses by type
- [x] Classes with fields, methods and `null`
- [ ] Enums, `match`
- [x] Object-oriented programming: `extends`, `override`, `super`, `interface`, `private` / `public`, constructors
- [x] Modules: `import` / `export`, several files per build
- [x] `extern func` declarations of C functions
- [x] Standard library: `std/math`
- [ ] Standard library: file I/O, command-line arguments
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
- **v0.3.0, structure (done).** Errors (`throw`, `try` / `catch` / `finally`, catchable runtime errors; done), `const`,
  classes, modules (`import` / `export`), `extern func` and `std/math`.
- **v0.4.0, object-oriented programming (done).** `var`, inheritance (`extends`, `override`, `super`), interfaces,
  `private` / `public`, constructors. `var` goes first because it is small and independent.
- **v0.5.0, types.** Enums and `match` (done), maps (this needs types with parameters), `for (T x in xs)` (done, it is rewritten into a plain `for` by the parser), and error values
  richer than a string: `catch` by type is only useful once classes can inherit, so it comes after v0.4.0.
  Maps may move to v0.6.0 if parameterized types turn out to be a release of their own.
- After that: memory management (reference counting), Unicode-aware strings, file I/O, lambdas.

## Arrays and lists (decided)

- `int[3] a = [1, 2, 3];` is a fixed-length array: the length is part of the type and cannot change.
- `int[] a = [1, 2, 3];` is a list that can grow with `push` and shrink with `pop`.
- `int[3] a;` holds three zeros, `int[] a;` is empty.
- `len`, `push` and `pop` are methods: `a.len()`, `a.push(x)`, `a.pop()`. Other built-ins stay plain functions: `print`, `substring(s, from, count)`.

## Classes (decided)

```
class Point {
    float x;
    float y;

    func length() -> float { return sqrt(this.x * this.x + this.y * this.y); }
    func moveBy(float dx) { this.x += dx; }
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

- Only `export func`, `export class` and `export const` can be imported. Variables cannot be exported.
- Statements are allowed at the top level only in the main file. An imported file may contain imports, declarations
  and variable or constant declarations; their initializers run at program start, imported files first. Import cycles
  are an error.
- All files are compiled into one program; names are prefixed with their file so equal names in different files do not
  clash. Names that are not exported stay private to the file.
- The standard library (`std/*.nl`) is written in NikLang, embedded in the compiler like the runtime, and reaches C
  through `extern func sqrt(float x) -> float;`. Built-ins such as `print` need no import.
- Third-party packages and a package manager are not planned for this release.
