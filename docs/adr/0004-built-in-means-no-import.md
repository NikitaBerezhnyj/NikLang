# Whatever mainstream languages build in is built in here, and `std/` holds only the rest

If Rust, Go, C#, Python and JavaScript provide something as part of the language, NikLang provides it without an import: `sort` and `map` on lists, `Map`, `Set`, character classification, assertions. Those that are not the language, the operating system, files, time, random numbers, math and later an HTTP server or database access, are modules imported as `std/<name>`. Library-sized built-ins are written in NikLang in `lib/core/`, which is embedded in the compiler and always loaded (the **core library**); a declaration in the user's own file with the same name shadows the core one.

## Considered Options

- **Everything in `std/`**, as the first plan had it (`std/list`, `std/collections`, `std/text`, `std/test`): a smaller core library, but a program needs an import to sort a list, and every user learns which module owns which obvious thing.
- **Everything in the compiler**: no import, but each built-in is a special case in sema and codegen. The core library keeps them ordinary generic code that monomorphization compiles on use.

## Consequences

- A user declaration may shadow a core name, as Python, JavaScript, Go, Rust and C# all allow for their built-in names. The alternative, forbidding it, would make every name added to the core library after 1.0 a breaking change for programs that already used it (a learner's own `Set` or `Stack` class, for example). Removing a core name still breaks programs, so core names are part of the compatibility promise.
- `std/math` stays a module because it shipped in 0.3.0 and programs import it.
- A core library function costs nothing in a program that does not use it, because only instantiated generics are emitted.
