# Whatever mainstream languages build in is built in here, and `std/` holds only the rest

If Rust, Go, C#, Python and JavaScript provide something as part of the language, NikLang provides it without an import: `sort` and `map` on lists, `Map`, `Set`, character classification, assertions. Those that are not the language, the operating system, files, time, random numbers, math and later an HTTP server or database access, are modules imported as `std/<name>`. Library-sized built-ins are written in NikLang in `lib/prelude.nl`, which is embedded in the compiler and always loaded; a declaration in the user's own file with the same name shadows the prelude's.

## Considered Options

- **Everything in `std/`**, as the first plan had it (`std/list`, `std/collections`, `std/text`, `std/test`): a smaller prelude, but a program needs an import to sort a list, and every user learns which module owns which obvious thing.
- **Everything in the compiler**: no import, but each built-in is a special case in sema and codegen. The prelude keeps them ordinary generic code that monomorphization compiles on use.

## Consequences

- Adding a name to the prelude is safe because user declarations shadow it; removing one breaks programs, so the prelude's names are part of the compatibility promise.
- `std/math` stays a module because it shipped in 0.3.0 and programs import it.
- A prelude function costs nothing in a program that does not use it, because only instantiated generics are emitted.
