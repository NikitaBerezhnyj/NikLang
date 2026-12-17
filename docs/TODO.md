# TODO

Releases 0.9.0 to 1.0.0. Behaviour of each feature is in docs/SPEC.md, hard decisions in docs/adr/. Every task adds its tests to CMakeLists.txt under the names given in Do, runs the whole suite before it finishes, and updates docs/grammar.txt when syntax changes.

## feat: command line

- [ ] refactor: replace -t, -p and -r with --dump-tokens, --dump-ast and a default run
  - Do: In src/main.cpp make `niklang file.nl` build in a temporary directory, run and delete the executable, exiting with the program's exit code (this is today's `-r`). Rename `-t` to `--dump-tokens` and `-p` to `--dump-ast`, and `-c` to `--check`; the old spellings stop existing. Update every `add_golden_test` in CMakeLists.txt and the run_golden script so the tests use the new spellings (a run test passes no flag). Add tests `cli_dump_tokens` and `cli_dump_ast` that run the new flags on one small file and match its output with PASS_REGULAR_EXPRESSION. Update the options table and the "Running the Project" text in README.md, and document the two development flags in AGENTS.md under Commands.
  - Done when: all existing tests pass on the new spellings and `niklang -t file.nl` is rejected.
  - Check: `cmake -S . -B build -G Ninja && cmake --build build && ctest --test-dir build -R cli_dump_ast --no-tests=error`
- [ ] feat: add --help, --version, -o in any position and clear usage errors
  - Do: Replace the hand-written flag handling in main.cpp with a small argument parser following SPEC "Command line": `-h` / `--help` prints usage to stdout and exits 0, `--version` and `-V` print `niklang X.Y.Z`, `-o <exe>` may come before or after the file, `--emit-ir` and `--check` keep working, no arguments or an unknown option or a missing file give one line saying what is wrong plus "try niklang --help" on stderr with exit code 2. A compile error exits 1. `--dump-tokens` and `--dump-ast` are accepted but not listed in the help. Add tests `cli_help`, `cli_version_short`, `cli_usage_error` (exit code 2, use WILL_FAIL or a cmake script) and `cli_build_output`, which is a cmake script test that builds a small program with `-o` in the build directory, runs the executable and compares its output.
  - Done when: the four tests pass and README.md describes the new command line.
  - Check: `cmake -S . -B build -G Ninja && cmake --build build && ctest --test-dir build -R cli_build_output --no-tests=error`

## feat: methods on primitive types

- [ ] feat: add compareTo, equals, hashCode and toString to the primitive types and enums
  - Do: `int`, `float`, `bool`, `char`, `string` and every enum get the methods `compareTo(T other) -> int` (negative, zero, positive; strings by code point; a NaN `float` orders after every number and equals itself), `equals(T other) -> bool`, `hashCode() -> int` and `toString() -> string`, callable on any expression of that type (`x.compareTo(y)`, `name.hashCode()`). Hashing of strings and floats is done in rt.c (FNV-1a over the UTF-8 bytes for strings, the bit pattern for floats, the code or ordinal otherwise); equal values must give equal hashes, and `-0.0` equals `0.0`. The interfaces themselves come in "bounds and built-in interfaces"; do not add them here. Test name `run_primitive_methods`, also in the `stress_*` list.
  - Done when: the methods work on variables, literals in parentheses, fields and call results, and `toString()` matches the existing `toString(x)` built-in.
  - Check: `cmake -S . -B build -G Ninja && cmake --build build && ctest --test-dir build -R run_primitive_methods --no-tests=error`

## feat: generic functions

- [ ] feat: parse type parameters and explicit type arguments on functions
  - Do: Grammar and parser for `func name<T, U>(...)`, `export func name<T>(...)` and calls `name<int>(x)`, `empty<string>()`. A call with type arguments is told apart from a comparison by parsing speculatively: `<` starts type arguments only when a matching `>` is followed by `(`. Add the nodes to the AST and to the `--dump-ast` printer. Errors with line and column for an empty list `<>`, a repeated parameter name, a missing `>`, and a type parameter named like a type that exists. Update docs/grammar.txt. Tests `ast_generic_functions` (golden tree) and `ast_generic_functions_errors`.
  - Done when: the golden trees are stable and ordinary comparisons such as `a < b > (c)` still parse as before.
  - Check: `cmake -S . -B build -G Ninja && cmake --build build && ctest --test-dir build -R ast_generic_functions --no-tests=error`
- [ ] feat: check generic function bodies and infer type arguments
  - Do: In sema give each type parameter a scope and treat it as an opaque type in the body, following ADR 0002: copy, pass, return, `==` and `!=`, arrays, lists and `T?` of it, nothing else. Infer type arguments from the call's arguments (arrays and lists included, `T[]` against `int[]`), accept explicit ones, and report: a type parameter that cannot be inferred, a wrong number of type arguments, two arguments that disagree (`T` is `int` and `string`), and an operation the opaque type does not allow. Bounds are not part of this task. Tests `check_generic_functions` (golden checker output, valid and invalid programs).
  - Done when: valid generic functions pass `--check` and every error above has a message with line and column.
  - Check: `cmake -S . -B build -G Ninja && cmake --build build && ctest --test-dir build -R check_generic_functions --no-tests=error`
- [ ] feat: compile generic functions by monomorphization
  - Do: In codegen emit one copy of a generic function per distinct tuple of type arguments, with mangled names, shared between call sites, including instantiations made inside other generic functions, recursive generic functions, and exported generic functions imported from another file. Limit nesting to 32 and report "generic instantiation too deep" at the call. Tests `run_generic_functions`, `run_modules_generics` (test/modules/generics/), and add the first to the `stress_*` list.
  - Done when: `first<T>`, `swap<T>`, a generic recursive function and a generic function that calls another generic one all run correctly with `int`, `string`, a class and a struct.
  - Check: `cmake -S . -B build -G Ninja && cmake --build build && ctest --test-dir build -R run_modules_generics --no-tests=error`

## feat: generic types

- [ ] feat: parse generic classes, structs and interfaces and type arguments in types
  - Do: Grammar and parser for `class Box<T>`, `struct Pair<A, B>`, `interface Container<T>`, `extends Base<T>`, `implements Container<T>`, the type `Box<int>` and `Box<int>?` and `Box<int>[]`, `new Box<int>(1)` and the literal `Box<int> { value: 1 }`. Nested `Box<Box<int>>` works: the lexer's `>>` is split by the parser, not by a lexer rule that would break shifts later. Add AST nodes and dump output, update docs/grammar.txt. Tests `ast_generic_types`, `ast_generic_types_errors`.
  - Done when: existing expressions with `<` and `>` parse as before and the golden trees cover every form above.
  - Check: `cmake -S . -B build -G Ninja && cmake --build build && ctest --test-dir build -R ast_generic_types --no-tests=error`
- [ ] feat: check generic types
  - Do: Sema for generic classes, structs and interfaces following ADR 0002: bodies checked once with opaque type parameters; fields, methods, constructors and static members substituted per use; `Box<int>` needs exactly the declared number of type arguments; type arguments are never inferred for types; a generic class may extend or implement a generic type with its own or concrete type arguments (`class IntBox extends Box<int>`, `class Stack<T> implements Container<T>`); `Box<int>` and `Box<string>` are different types; a self-referencing `Node<T>` with a `Node<T>?` field works. Tests `check_generic_types` with valid and invalid programs.
  - Done when: every rule above has a passing and a failing example with a line and column message.
  - Check: `cmake -S . -B build -G Ninja && cmake --build build && ctest --test-dir build -R check_generic_types --no-tests=error`
- [ ] feat: compile generic types by monomorphization
  - Do: Codegen emits one class or struct layout, method set and vtable per distinct tuple of type arguments; a struct such as `Pair<int, float>` stays inline in arrays and lists; a static field exists once per instantiation; generic types exported from a file can be imported and instantiated in another; `==` on a generic struct works field by field. Tests `run_generic_types`, `run_modules_generic_types` (test/modules/generic_types/), both also in the `stress_*` list where they allocate.
  - Done when: `Box<T>`, `Stack<T>` with a list inside, a linked `Node<T>`, `Pair<A, B>` as a struct in a list and an interface-typed `Container<int>` variable all run correctly.
  - Check: `cmake -S . -B build -G Ninja && cmake --build build && ctest --test-dir build -R run_modules_generic_types --no-tests=error`

## feat: bounds and built-in interfaces

- [ ] feat: add bounds written as interfaces
  - Do: Grammar, parser and sema for `<T extends Comparable<T>>` on functions, classes, structs and interfaces, one bound per type parameter (a bound may mention other type parameters of the same list). Inside the generic, the members of the bound's interface are available on a value of that type and the bound's operations are checked; at every use the type argument must satisfy the bound or the error names the type, the bound and the missing method. Until the built-in interfaces exist, test with an interface declared in the test file. Tests `check_bounds`, `run_bounds`.
  - Done when: a generic `max<T extends Shape>` over a user interface works and every violation is reported at the call.
  - Check: `cmake -S . -B build -G Ninja && cmake --build build && ctest --test-dir build -R run_bounds --no-tests=error`
- [ ] feat: add the built-in interfaces Comparable, Hashable and Stringable
  - Do: Declare `Comparable<T>`, `Hashable<T>` and `Stringable` as built-in names available without an import, with the methods in SPEC. `int`, `float`, `bool`, `char`, `string` and enums satisfy them through the methods added earlier; classes and structs satisfy them with `implements`. An unbounded `T` still cannot be printed, a `T extends Stringable` can. Test `run_builtin_interfaces` covering a bounded function used with `int`, `string`, an enum, a class and a struct.
  - Done when: `func largest<T extends Comparable<T>>(T[] xs) -> T` works for all five kinds.
  - Check: `cmake -S . -B build -G Ninja && cmake --build build && ctest --test-dir build -R run_builtin_interfaces --no-tests=error`

## feat: list functions

- [ ] feat: add std/list with sort, contains and indexOf
  - Do: New `lib/list.nl` exporting `sort<T extends Comparable<T>>(T[] xs)` (in place, stable, O(n log n), merge sort), `contains<T>(T[] xs, T x) -> bool` and `indexOf<T>(T[] xs, T x) -> int` (`-1` if absent), both comparing with `==`. Accept whatever the language already allows for arrays and lists of `T`; say in docs/grammar.txt which. Test `run_std_list` (ints, strings, structs, sorting 10000 elements, an already sorted list, an empty list), also in the `stress_*` list.
  - Done when: `import { sort, contains, indexOf } from "std/list";` works.
  - Check: `cmake -S . -B build -G Ninja && cmake --build build && ctest --test-dir build -R run_std_list --no-tests=error`

## feat: Map and Set

- [ ] feat: add Map to std/collections
  - Do: New `lib/collections.nl` with `export struct Entry<K, V>` (fields `key`, `value`) and `export class Map<K extends Hashable<K>, V>`: `put`, `get` (returns `V?`), `has`, `remove` (returns bool), `len`, `clear`, `keys()`, `values()`, `entries()`. A hash table that doubles at load factor 0.75, collisions by chaining or open addressing as you see fit, iteration in insertion order (removals keep the order of the rest). Test `run_std_map` (int and string keys, a struct key that implements `Hashable`, 100000 insertions and removals, `get` of a missing key, iteration order after removals), also in the `stress_*` list.
  - Done when: the test passes and 100000 insertions take well under a second at the default optimization level.
  - Check: `cmake -S . -B build -G Ninja && cmake --build build && ctest --test-dir build -R run_std_map --no-tests=error`
- [ ] feat: add Set to std/collections
  - Do: `export class Set<T extends Hashable<T>>` with `add` (returns true if new), `has`, `remove`, `len`, `clear`, `items()`, insertion order, built on `Map` or sharing its table. Test `run_std_set`, also in the `stress_*` list.
  - Done when: the test passes with ints, strings and enum values.
  - Check: `cmake -S . -B build -G Ninja && cmake --build build && ctest --test-dir build -R run_std_set --no-tests=error`

## chore: release 0.9.0

- [ ] chore: release 0.9.0
  - Do: Set `VERSION` to 0.9.0. Move v0.9.0 to "Released" in docs/ROADMAP.md. Bring docs/grammar.txt up to date with everything added since 0.8.0 and add a short generics and `Map` example to README.md. Run the whole suite and fix what fails.
  - Done when: the full suite passes and `niklang --version` prints `niklang 0.9.0`.

## feat: function types

- [ ] feat: parse function types
  - Do: Type syntax `func(int, string) -> bool`, `func(int)` (returns nothing), `func() -> func(int) -> int` (the arrow is right-associative), and `(func(int) -> int)?` and `(func(int) -> int)[]` with parentheses, since `func() -> int?` means a function returning `int?`. Allowed wherever a type is: variables, parameters, fields, returns, type arguments. Update the AST dump and docs/grammar.txt. Tests `ast_function_types`, `ast_function_types_errors`.
  - Done when: the golden trees cover every form above and existing programs parse unchanged.
  - Check: `cmake -S . -B build -G Ninja && cmake --build build && ctest --test-dir build -R ast_function_types --no-tests=error`
- [ ] feat: check function values
  - Do: Sema for function types per SPEC v0.10.0: a named top-level function is a value of its function type, assignment needs exactly equal parameter and result types, a call through a variable, field, parameter, list element or returned function is checked like a direct call, `==` on function values is an error, a function value is never `null` unless its type is nullable. Generic inference works from named functions (`apply(5, double)` infers `T` and `R`). Test `check_function_types`.
  - Done when: each rule has a passing and a failing example.
  - Check: `cmake -S . -B build -G Ninja && cmake --build build && ctest --test-dir build -R check_function_types --no-tests=error`
- [ ] feat: compile function values
  - Do: Represent a function value as the heap block of ADR 0003 (named functions use a static block), pass the block as a hidden first argument and call through the code pointer. Works for function values in locals, fields, lists, struct fields, as arguments, as results, as type arguments of generics (`Map<string, func(int) -> int>`), across modules, and survives the collector. Tests `run_function_values`, plus `stress_function_values`.
  - Done when: a dispatch table of functions in a `Map`, a function returning a function, and a list of functions all run correctly.
  - Check: `cmake -S . -B build -G Ninja && cmake --build build && ctest --test-dir build -R run_function_values --no-tests=error`

## feat: lambdas and closures

- [ ] feat: parse lambdas
  - Do: `(x) => x * 2`, `(int a, int b) => a + b`, `() => { print("hi"); }` as expressions; a lambda is told from a parenthesized expression by looking for `)` followed by `=>`. Expression body or block body. AST nodes, dump output, docs/grammar.txt. Tests `ast_lambdas`, `ast_lambdas_errors`.
  - Done when: `(a) + b` and `(a)` as grouped expressions still parse as before.
  - Check: `cmake -S . -B build -G Ninja && cmake --build build && ctest --test-dir build -R ast_lambdas --no-tests=error`
- [ ] feat: check lambdas and infer their types
  - Do: A lambda's parameter types come from the expected function type (assignment, argument, return, field) and must be written when there is none; the result type comes from the body (the expected type when it is a block that returns). Generic inference runs left to right: arguments before the lambda fix the type parameters the lambda parameters need, then the lambda's result fixes the rest (`map(xs, (x) => x.toString())`). Errors: a parameter type that cannot be known, a body that does not return the expected type, wrong parameter count, a lambda where no function type is expected and no types are written. Test `check_lambdas`.
  - Done when: each rule has a passing and a failing example.
  - Check: `cmake -S . -B build -G Ninja && cmake --build build && ctest --test-dir build -R check_lambdas --no-tests=error`
- [ ] feat: compile lambdas and closures that capture variables by reference
  - Do: Capture analysis and codegen following ADR 0003: captured locals and parameters move to heap boxes shared by every closure that sees them, `this` can be captured, lambdas nest, a lambda can call itself through a captured variable, the `for-in` variable is new per iteration and a C-style `for` variable is one variable. A closure keeps its captures alive for the collector. Tests `run_closures` (counter factory, two closures sharing one variable, closures made in loops of both kinds, a closure stored in a list and a field, captured struct and class values) and add `run_closures` to the `stress_*` list.
  - Done when: the test passes in normal and stress mode.
  - Check: `cmake -S . -B build -G Ninja && cmake --build build && ctest --test-dir build -R run_closures --no-tests=error`

## feat: list operations with function values

- [ ] feat: add map, filter, reduce, forEach and sortBy to std/list
  - Do: In `lib/list.nl`: `map<T, R>(T[] xs, func(T) -> R f) -> R[]`, `filter<T>(T[] xs, func(T) -> bool f) -> T[]`, `reduce<T, A>(T[] xs, A initial, func(A, T) -> A f) -> A`, `forEach<T>(T[] xs, func(T) -> void f)`, `sortBy<T>(T[] xs, func(T, T) -> int compare)` (in place, stable, same algorithm as `sort`). Test `run_std_list_functions` including a chain over a list of structs, a closure with state, and an exception thrown inside a callback, also in the `stress_*` list.
  - Done when: `sortBy(people, (a, b) => a.age.compareTo(b.age))` sorts a list of structs.
  - Check: `cmake -S . -B build -G Ninja && cmake --build build && ctest --test-dir build -R run_std_list_functions --no-tests=error`

## chore: release 0.10.0

- [ ] chore: release 0.10.0
  - Do: Set `VERSION` to 0.10.0, update docs/ROADMAP.md and docs/grammar.txt, add a short lambda example to README.md, run the whole suite and fix what fails.
  - Done when: the full suite passes and `niklang --version` prints `niklang 0.10.0`.

## feat: Unicode text

- [ ] feat: add unicode escapes in strings and chars and byteLen
  - Do: `"\u{044F}"` and `'\u{1F600}'` in the lexer (one to six hex digits, valid scalar values only, error otherwise, also inside template literals), and the built-in `byteLen(s)` (bytes of the UTF-8 text) in the form `len` has. Tests `tokens_unicode_escapes`, `run_unicode_escapes`.
  - Done when: `"\u{41}\u{44f}".len()` is 2 and `byteLen` of it is 3.
  - Check: `cmake -S . -B build -G Ninja && cmake --build build && ctest --test-dir build -R run_unicode_escapes --no-tests=error`
- [ ] feat: add Unicode-aware toUpper and toLower
  - Do: `toUpper(s)` and `toLower(s)` in the form of the existing string built-ins, implemented in rt.c with range tables for one-to-one mappings in Basic Latin, Latin-1, Latin Extended-A and B and Additional, Greek, Cyrillic and Armenian; other characters, and characters with multi-character mappings such as `ß`, are unchanged (say so in docs/grammar.txt). Test `run_case_mapping` with Latin, Ukrainian, Greek and a character outside the tables.
  - Done when: `toUpper("привіт")` is `ПРИВІТ` and `toLower("ΣΑΣ")` maps each letter on its own.
  - Check: `cmake -S . -B build -G Ninja && cmake --build build && ctest --test-dir build -R run_case_mapping --no-tests=error`

## feat: string helpers

- [ ] feat: add contains, startsWith, endsWith, trim and replace for strings
  - Do: In the same form as `indexOf` and `repeat`. `trim` removes Unicode whitespace at both ends, `replace(s, old, new)` replaces every non-overlapping occurrence from the left and does nothing for an empty `old`. Written in rt.c or in NikLang, whichever the existing helpers use. Test `run_string_helpers` with Cyrillic text, empty strings and overlapping patterns.
  - Done when: all five work on ASCII and Cyrillic text.
  - Check: `cmake -S . -B build -G Ninja && cmake --build build && ctest --test-dir build -R run_string_helpers --no-tests=error`
- [ ] feat: add split and join
  - Do: `split(s, separator) -> string[]` (an empty separator splits into characters, an empty string gives one empty element, adjacent separators give empty elements) and `join(parts, separator) -> string`, in the same form as the other string helpers. Test `run_string_split_join`, also in the `stress_*` list.
  - Done when: `join(split(s, ","), ",") == s` for the test strings.
  - Check: `cmake -S . -B build -G Ninja && cmake --build build && ctest --test-dir build -R run_string_split_join --no-tests=error`

## feat: files

- [ ] feat: add a file API to the runtime
  - Do: In rt.c a table of open files addressed by `int` handles, with open (modes read, write, append), read a line, read everything, write, flush, close, exists and remove. Paths are UTF-8; on Windows convert to UTF-16 and use the wide functions so Cyrillic paths work. Failures set the catchable error string used by the other runtime errors. Reading validates the bytes as UTF-8 the way `input()` does. Bind them with `extern func` declarations inside the test file for now. Test `run_io_runtime` writes, appends and reads back a temporary file in the working directory and removes it.
  - Done when: the test passes, including a file whose name is Cyrillic.
  - Check: `cmake -S . -B build -G Ninja && cmake --build build && ctest --test-dir build -R run_io_runtime --no-tests=error`
- [ ] feat: add std/io
  - Do: New `lib/io.nl` per SPEC: `readFile`, `writeFile`, `appendFile`, `exists`, `removeFile`, `export class IoError` with a `message` (thrown for every failure and printing through `toString`), and `export class File` with `static open(path, mode)`, `readLine() -> string?` (null at the end), `readAll`, `write`, `writeLine`, `close`; using a closed file or opening a missing one throws `IoError`; a second `close` does nothing. Note the `try` / `finally` pattern in docs/grammar.txt. Tests `run_std_io` and `run_std_io_errors`, which clean up their files.
  - Done when: both tests pass and an `IoError` can be caught by type.
  - Check: `cmake -S . -B build -G Ninja && cmake --build build && ctest --test-dir build -R run_std_io_errors --no-tests=error`

## feat: process environment

- [ ] feat: add std/os with args, env and exit
  - Do: New `lib/os.nl` per SPEC: `args()`, `env(name) -> string?`, `exit(code)` (no `finally` blocks run, buffered output is flushed). `niklang file.nl -- a b` passes `a b` to the program; a built executable gets its arguments directly. Arguments and environment values are repaired as UTF-8 like input, and on Windows read as UTF-16. Tests `run_std_os` and `cli_program_args` (a cmake script test that runs the compiler with `--` arguments and compares the output).
  - Done when: both pass and an uncaught error still exits with code 1.
  - Check: `cmake -S . -B build -G Ninja && cmake --build build && ctest --test-dir build -R cli_program_args --no-tests=error`

## feat: time and random

- [ ] feat: add std/time
  - Do: New `lib/time.nl`: `nowMillis() -> int` (Unix time), `monotonicNanos() -> int`, `sleep(ms)`. Test `run_std_time` checks that the monotonic clock never goes back and that `sleep(50)` takes at least 40 ms.
  - Done when: the test is stable on Windows and Linux.
  - Check: `cmake -S . -B build -G Ninja && cmake --build build && ctest --test-dir build -R run_std_time --no-tests=error`
- [ ] feat: add std/random
  - Do: New `lib/random.nl` per SPEC. The generator is xoshiro256** seeded through splitmix64 from the `int` seed, implemented in rt.c and bound with `extern func` (the language has no wrapping arithmetic), with the state in a runtime table addressed by an `int` handle owned by the `Random` object. `nextInt(max)` throws a catchable error for `max <= 0` and has no modulo bias, `nextRange(low, high)` includes both ends, `nextFloat()` is in [0, 1), `shuffle<T>(T[] xs)` is Fisher-Yates. Test `run_std_random` with fixed expected numbers for seed 42 (the first values of the reference algorithm, so they match on every platform).
  - Done when: the same seed gives the same sequence and the test passes in normal and stress mode.
  - Check: `cmake -S . -B build -G Ninja && cmake --build build && ctest --test-dir build -R run_std_random --no-tests=error`

## feat: character functions

- [ ] feat: add std/text with character classification and code points
  - Do: New `lib/text.nl`: `isLetter`, `isDigit`, `isWhitespace`, `isUpper`, `isLower` on `char`, `codePoint(c) -> int`, `charFromCodePoint(n) -> char` (catchable error for invalid values). Use range tables in rt.c covering the same blocks as the case mapping plus ASCII and Unicode decimal digits and whitespace. Test `run_std_text`.
  - Done when: the test passes with Latin, Cyrillic, Greek, digits and an emoji.
  - Check: `cmake -S . -B build -G Ninja && cmake --build build && ctest --test-dir build -R run_std_text --no-tests=error`

## chore: release 0.11.0

- [ ] chore: release 0.11.0
  - Do: Set `VERSION` to 0.11.0, update docs/ROADMAP.md and docs/grammar.txt (including the notes that say strings are bytes), run the whole suite and fix what fails.
  - Done when: the full suite passes and `niklang --version` prints `niklang 0.11.0`.

## feat: diagnostics with source excerpts

- [ ] feat: show the source line and a caret in error messages
  - Do: Print every diagnostic as `file:line:col: error: message`, then the source line (tabs shown as four spaces) and a line with `^` under the column; imported files show their own line. Count columns in characters so Cyrillic lines line up. Add the development flag `--plain-diagnostics` that keeps the one-line form and make the golden test runner pass it to every existing test, so no existing golden file changes. Excerpts are on in every other case. Test `cli_excerpts` (a cmake script test with a type error in a Cyrillic line and an error in an imported file).
  - Done when: `niklang bad.nl` shows the excerpt and all existing tests still pass unchanged.
  - Check: `cmake -S . -B build -G Ninja && cmake --build build && ctest --test-dir build -R cli_excerpts --no-tests=error`

## feat: formatter

- [ ] feat: add a token-based formatter core
  - Do: Add `src/format.{hpp,cpp}` with `format(source, options) -> string` working on the token stream (extend the lexer so comments and blank lines are available to it without changing any existing token golden file). Behaviour per SPEC "v0.12.0": indentation by braces, spacing around operators and after commas, brace style option, at most one blank line in a row, trailing whitespace removed, final newline, line endings, comments kept in place, long parameter, argument and element lists wrapped one item per line when over `max_line_length`. Options is a plain struct with defaults (4 spaces, 120 columns, same-line braces, LF). Tests `format_core`: input and expected pairs in test/format/ run through a cmake script that formats the input and compares.
  - Done when: formatting a messy file gives the expected one, and formatting the result again changes nothing.
  - Check: `cmake -S . -B build -G Ninja && cmake --build build && ctest --test-dir build -R format_core --no-tests=error`
- [ ] feat: read formatting options from .editorconfig
  - Do: Parse `.editorconfig` (comments with `#` and `;`, `root = true`, sections with the glob forms `*`, `*.nl`, `*.{nl,txt}` and `**`), search from the file's folder upwards, nearer files and later sections win. Map `indent_style`, `indent_size` (also `tab_width` for tabs), `max_line_length`, `end_of_line`, `insert_final_newline`, `trim_trailing_whitespace` and `niklang_brace_style` onto the formatter options; unknown keys and values are ignored. Test `format_editorconfig` with a folder tree of configs.
  - Done when: the same file formats differently under two different `.editorconfig` files, as the test expects.
  - Check: `cmake -S . -B build -G Ninja && cmake --build build && ctest --test-dir build -R format_editorconfig --no-tests=error`
- [ ] feat: add the niklang format command
  - Do: `niklang format <file-or-folder>...` rewrites `.nl` files in place (folders are searched recursively, files already formatted are not touched), `--check` prints the files that would change and exits 1, `--stdout` prints the result for one file, `-` reads standard input. A file that does not parse is reported and left alone. Add the command to `--help` and README.md. Test `cli_format`.
  - Done when: the test passes with all four modes.
  - Check: `cmake -S . -B build -G Ninja && cmake --build build && ctest --test-dir build -R cli_format --no-tests=error`
- [ ] test: check that formatting keeps the syntax tree
  - Do: A cmake script test `format_roundtrip` that formats every `.nl` file under test/ and lib/ that parses to a temporary folder and compares `--dump-ast` of the original and the formatted file, and also checks that formatting twice changes nothing. Fix every formatter bug it finds. Do not reformat the files in the repository.
  - Done when: the test passes over all files.
  - Check: `cmake -S . -B build -G Ninja && cmake --build build && ctest --test-dir build -R format_roundtrip --no-tests=error`

## feat: test runner

- [ ] feat: parse and check test blocks
  - Do: `test "name" { ... }` at the top level of any file. `test` is a contextual keyword: it starts a block only at the top level when a string literal follows, so programs using `test` as a name keep working. A test block is a function with no parameters and no result that sees the declarations of its file and its imports; the name must be a unique string literal. Outside `niklang test` blocks are checked and ignored (not compiled in). Update docs/grammar.txt and the AST dump. Tests `ast_test_blocks`, `check_test_blocks`.
  - Done when: a file with test blocks still runs normally and a duplicate name or a non-literal name is an error.
  - Check: `cmake -S . -B build -G Ninja && cmake --build build && ctest --test-dir build -R check_test_blocks --no-tests=error`
- [ ] feat: add std/test with assertions
  - Do: New `lib/test.nl`: `assert(bool condition)`, `assertEqual<T>(T expected, T actual)`, `assertNotEqual<T>`, `fail(string message)`, each throwing a catchable `AssertionError` object with a `message` that shows both values for `assertEqual` when the type is `Stringable` (otherwise just says they differ). Test `run_std_test` calls them inside `try` blocks.
  - Done when: each assertion passes and fails as expected.
  - Check: `cmake -S . -B build -G Ninja && cmake --build build && ctest --test-dir build -R run_std_test --no-tests=error`
- [ ] feat: add the niklang test command
  - Do: `niklang test <file-or-folder>...` finds `*.test.nl` files (folders recursively; with no arguments, the current folder), compiles each file together with a generated entry point that runs its test blocks in order, each in its own `try`, and prints `PASS name` or `FAIL name: message` (a runtime error counts as failure) and a final line `N passed, M failed`. Exit code 0 when all pass, 1 otherwise. `--filter text` runs only tests whose name contains the text. Tests `cli_test_runner` (a folder with passing and failing tests) and `run_test_blocks_ignored`. Add the command to `--help` and README.md.
  - Done when: the tests pass and a failing test shows its message.
  - Check: `cmake -S . -B build -G Ninja && cmake --build build && ctest --test-dir build -R cli_test_runner --no-tests=error`

## chore: release 0.12.0

- [ ] chore: release 0.12.0
  - Do: Set `VERSION` to 0.12.0, update docs/ROADMAP.md and docs/grammar.txt, run the whole suite and fix what fails.
  - Done when: the full suite passes and `niklang --version` prints `niklang 0.12.0`.

## feat: optimization

- [ ] feat: add -O levels and test the compiler at every level
  - Do: `-O0`, `-O1`, `-O2`, `-O3` pass the matching level to clang for both the program and the runtime; the default is `-O2`; show them in `--help`. Add tests `cli_optimization_levels`, and `opt_O0_<name>` and `opt_O3_<name>` copies of a broad set of run tests (at least the ones in the `stress_*` list, plus `run_closures` and `run_std_map`), and `opt_O2_stress_<name>` for the stress list running with `NL_GC_STRESS=1`. The conservative collector and the optimizer can disagree (pointers kept only in registers, derived pointers): fix every failure in codegen or the runtime and write what you learn in docs/PROGRESS.md.
  - Done when: the whole suite passes at the default level, and the copies pass at `-O0` and `-O3`.
  - Check: `cmake -S . -B build -G Ninja && cmake --build build && ctest --test-dir build -R opt_O3_gc --no-tests=error`
- [ ] feat: add benchmarks
  - Do: A `bench/` folder with programs that each run about a second at `-O2`: recursive `fib`, a numeric float loop, string building, sorting a million ints, `Map` insert and lookup, a list of structs, closures in a loop, and allocation of short-lived objects. A CMake custom target `bench` runs every program at `-O0` and `-O2` with `cmake -E time` and prints the timings. Write the first results and the machine in docs/PROGRESS.md.
  - Done when: the target runs all programs without error.
  - Check: `cmake -S . -B build -G Ninja && cmake --build build --target bench`

## feat: fuzzing

- [ ] test: add a mutation fuzzer for the lexer, parser and checker
  - Do: `tools/fuzz/frontend.cpp` built only with the CMake option `NIKLANG_BUILD_FUZZ` (default OFF): it takes every `.nl` file under test/ as a seed, applies deterministic mutations from a fixed seed (flip, delete, duplicate or splice bytes and lines, truncate, insert random and invalid UTF-8, swap tokens, deeply nest brackets and blocks), and runs lexer, parser, loader and sema in the same process with a time and recursion limit per input; any crash, hang, or sanitizer report fails. Register `fuzz_frontend` (a few thousand inputs, under a minute). Fix every defect it finds in the compiler, such as unbounded recursion on deep nesting, one `fix:` commit each, and keep each minimized input as a regression test.
  - Done when: `fuzz_frontend` passes with the fixed seed, and a run with a different seed (env or argument) for 100000 inputs finds nothing.
  - Check: `cmake -S . -B build-fuzz -G Ninja -DNIKLANG_BUILD_FUZZ=ON && cmake --build build-fuzz && ctest --test-dir build-fuzz -R fuzz_frontend --no-tests=error`
- [ ] test: fuzz compiled programs and the runtime
  - Do: `tools/fuzz/programs.cpp` (same option) mutates the programs in test/run, builds those that pass the checker with the real toolchain, runs them with a timeout and a memory limit, and fails if one dies from a signal or sanitizer report instead of ending normally or with a NikLang runtime error. Register `fuzz_programs` with a small fixed number of inputs. Fix every defect found in codegen or rt.c, one `fix:` commit each with a regression test.
  - Done when: `fuzz_programs` passes and a longer run with another seed finds nothing.
  - Check: `cmake -S . -B build-fuzz -G Ninja -DNIKLANG_BUILD_FUZZ=ON && cmake --build build-fuzz && ctest --test-dir build-fuzz -R fuzz_programs --no-tests=error`
- [ ] chore: run the fuzzers under AddressSanitizer
  - Do: In .github/workflows/sanitize.yml add a job that builds with `-DNIKLANG_BUILD_FUZZ=ON` and AddressSanitizer plus UBSan (the same `NL_CFLAGS` settings as the existing job) and runs the `fuzz_` tests. It cannot be run locally on Windows; read the existing job closely and keep the YAML minimal.
  - Done when: the workflow file is valid YAML and mirrors the existing job.

## feat: out of memory

- [ ] feat: make running out of memory a catchable error
  - Do: When an allocation fails after a forced collection, throw the catchable error `out of memory` instead of exiting. Allocate the error value at startup so throwing it needs no memory. Add the environment variable `NL_HEAP_LIMIT=<bytes>` (documented in docs/grammar.txt) that makes the runtime treat that many live bytes as the limit, which is how the test triggers the error deterministically. Test `run_out_of_memory` (catch it, free the memory by dropping references, and allocate again).
  - Done when: the test passes in normal and stress mode and the program can continue after catching.
  - Check: `cmake -S . -B build -G Ninja && cmake --build build && ctest --test-dir build -R run_out_of_memory --no-tests=error`

## fix: security review

- [ ] fix: harden the compiler driver
  - Do: Review src/toolchain.cpp, src/loader.cpp, src/main.cpp and src/pathutil.hpp for what a hostile source file, path, file name or environment variable could do: shell quoting of paths and the `NL_CFLAGS` variable passed to clang and the C compiler, predictable or shared temporary names, symbolic links in import paths, import paths that escape the project, huge files and deep nesting. Fix what is exploitable, and write each finding with its decision in docs/PROGRESS.md. Add regression tests for each fix.
  - Done when: each finding is fixed or recorded as accepted with a reason, and the suite passes.
- [ ] fix: harden the runtime and the file API
  - Do: Review runtime/rt.c and lib/*.nl for: size arithmetic that can overflow in allocation, list growth and string building, out-of-bounds reads in UTF-8 handling, the collector's header and root handling, the file table (stale or negative handles, use after close), environment and argument handling, `extern func` string lifetimes. Fix what can corrupt memory or leak files, and add a test for each fix.
  - Done when: each finding is fixed or recorded as accepted with a reason, and the suite passes.
- [ ] docs: describe the security model in SECURITY.md
  - Do: Rewrite SECURITY.md in a few short sections: what a NikLang program can do (full access to files, environment and the process, there is no sandbox), what the compiler guarantees (memory safety of the language, the `extern func` boundary), how to report a vulnerability, which versions get fixes. Keep the existing reporting contact.
  - Done when: SECURITY.md matches what the review found.

## docs: freeze the language specification

- [ ] docs: audit the grammar and reserved words against the compiler
  - Do: Compare docs/grammar.txt with src/parser.cpp and src/lexer.cpp production by production. Fix every difference in the document, or in the compiler when it is a bug (with a test). Rewrite the stale notes (strings are UTF-8 text and not bytes, modules, the old built-in method list, struct, generics, function values, `format` and `test`). Add a complete list of reserved words and contextual keywords and a list of every built-in function and method. Make sure each grammar production appears in at least one test under test/.
  - Done when: grammar.txt describes exactly what the compiler accepts, and the suite passes.

## feat: documentation site

- [ ] feat: create the Astro Starlight site and the GitHub Pages workflow
  - Do: `website/` as an Astro project with the Starlight theme (use `npm create astro` style defaults with the latest stable versions, commit package-lock.json). Configure `site: "https://nikitaberezhnyj.github.io"` and `base: "/NikLang"`, the logo and favicon from assets/icon.png, a sidebar with the sections Getting started, Language, Standard library, Tools, Reference, and a splash landing page with the language in one sentence, a short example and an install link. Add `.github/workflows/docs.yml`: build the site on pushes and pull requests, deploy to GitHub Pages (`actions/upload-pages-artifact` and `actions/deploy-pages`) only on pushes to `main`. Keep .gitignore entries for `node_modules`, `dist` and `.astro`.
  - Done when: the site builds with no warnings about missing pages and the workflow is valid.
  - Check: `npm --prefix website ci && npm --prefix website run build`
- [ ] test: check the code samples in the documentation
  - Do: `website/scripts/check-samples.mjs` finds the compiler (`build/niklang` or `build/niklang.exe`, or the path in `NIKLANG`), extracts every fenced block tagged `nl` from `website/src/content/docs/**/*.md*` and runs `niklang --check` on it (blocks tagged `nl run` are also run, and compared with the block tagged `text` that follows them; blocks that are fragments are tagged `nl-fragment` and skipped). Add the npm script `samples`, run it in docs.yml after building the compiler, and write the rule in AGENTS.md.
  - Done when: it passes on the pages that exist and fails on a sample with a type error.
  - Check: `node website/scripts/check-samples.mjs`
- [ ] docs: write the getting started and installation pages
  - Do: Pages for installing the prebuilt binaries and the required tools on Windows and Linux, a first program, the command line (`run`, `-o`, `--check`, `--emit-ir`, `-O`, `format`, `test`, `--help`), editors (point to the VS Code extension repository), and building from source. Every code block is a checked sample.
  - Done when: the site builds and the samples pass.
- [ ] docs: write the language reference, part one
  - Do: Pages for values and types, variables and constants, operators, control flow (`if`, `while`, `for`, `for-in`, `switch` and `switch` expressions), functions, strings and text (UTF-8, characters, templates, escapes, the string helpers), arrays and lists, errors (`throw`, `try`, `catch`, `finally`, catchable runtime errors), and modules. Source of truth is the compiler and docs/grammar.txt; every claim has a checked sample.
  - Done when: the site builds and the samples pass.
- [ ] docs: write the language reference, part two
  - Do: Pages for classes, structs, interfaces, enums, access modifiers, inheritance, abstract and `final`, `static`, nullable types, generics and bounds, function types, lambdas and closures, and memory and safety (what the collector does, what is checked at run time, the `extern func` boundary; summarize docs/adr/0001-garbage-collector.md for readers and not for implementers). Every claim has a checked sample.
  - Done when: the site builds and the samples pass.
- [ ] docs: write the standard library reference
  - Do: One page per module in lib/ (`std/math`, `std/list`, `std/collections`, `std/io`, `std/os`, `std/time`, `std/random`, `std/text`, `std/test`) plus a page for the built-in functions and the string helpers; list every exported name with its signature, behaviour, errors it throws, and a checked example. Read the sources in lib/ so nothing is missed or invented.
  - Done when: the site builds, the samples pass, and every exported name of every module appears.
- [ ] docs: write the tools pages, the grammar and the compatibility promise
  - Do: Pages for `niklang format` (every `.editorconfig` key with its default), `niklang test` (the test syntax, assertions, filtering, exit codes), diagnostics, the optimization levels and benchmarks, the full grammar (move docs/grammar.txt into `website/src/content/docs/reference/grammar.md`, delete the old file, update every link to it), and the compatibility promise from SPEC "v1.0.0" with a changelog page that lists every release from 0.2.0 using the git history and docs/ROADMAP.md.
  - Done when: the site builds, the samples pass, and no link points to docs/grammar.txt.
- [ ] docs: shorten the README and update the contributing guide
  - Do: Cut README.md to about 80 lines: what NikLang is, one short example, install and first run, links to the documentation site (`https://nikitaberezhnyj.github.io/NikLang/`), license, contributing. Remove the duplicated language tour and the old flag table. Rewrite CONTRIBUTING.md around this project: build, test, golden tests, branches and Conventional Commits, how to add a language feature (grammar, lexer, parser, sema, codegen, tests, docs), the development flags. Fix the link to the roadmap and check that no document still mentions removed files.
  - Done when: README.md and CONTRIBUTING.md are accurate and every link in them works.

## chore: macOS builds

- [ ] chore: build and test macOS binaries without blocking the release
  - Do: In .github/workflows/release.yml add a separate `macos` job (`macos-latest`, `continue-on-error: true`, not listed in `needs` of the release job) that installs ninja and LLVM with Homebrew, builds, runs the tests, and uploads a `niklang-vX.Y.Z-macos-arm64.tar.gz` that a later step of the release job attaches when it exists. Check that src/toolchain.cpp does not assume x86_64 or Windows where macOS needs something else (target triple, linker, `cc`). It cannot be run locally; keep the change small and say in docs/PROGRESS.md that the first run on GitHub is the verification.
  - Done when: the workflow file is valid YAML and a failed macOS job cannot stop a release.

## chore: release 1.0.0

- [ ] chore: release 1.0.0
  - Do: Set `VERSION` to 1.0.0. In docs/ROADMAP.md move v1.0.0 to "Released" and keep v1.1.0 (language server and VS Code checks) as the only planned item. Run the whole suite, the stress and optimization variants, the formatter round trip, and the site build with its samples, and fix what fails. Write a final entry in docs/PROGRESS.md saying what the user must do: enable GitHub Pages with source "GitHub Actions", merge `dev` into `main`, and check the macOS job on the first run.
  - Done when: everything above passes and `niklang --version` prints `niklang 1.0.0`.
