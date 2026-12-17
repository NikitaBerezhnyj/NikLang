# Generics are compiled by monomorphization and checked once against their bounds

`class Box<T>` and `func first<T>(T[] xs) -> T` produce one copy of the code per distinct tuple of type arguments, so `Box<int>` stores its `int` inline and `Point[]` of structs stays one block of memory. The body of a generic is checked once with each type parameter treated as opaque: an unbounded `T` can be copied, passed, returned, compared with `==` and `!=`, stored in arrays, lists, fields and `T?`, and nothing else. A bound `T extends Comparable<T>` adds the members of that interface. Generic code that compiles therefore works for every type that satisfies the bounds, and errors are reported inside the generic, not at some instantiation far from it.

## Considered Options

- **Erasure with boxing** (Java): every `T` becomes a heap reference, which defeats inline structs and makes `Map<int, int>` allocate per entry. Rejected.
- **Checking only at instantiation** (C++ templates): the simplest to build, but errors point into library code and "it compiled" says nothing about other types. Rejected because the 1.0 promise is about not breaking programs.

## Consequences

- A bound is always one interface. `Comparable<T>`, `Hashable<T>` and `Stringable` are built in. The primitive types and enums satisfy them through built-in methods (`compareTo`, `equals`, `hashCode`, `toString`), so `sort` and `Map` need no special case for `int` or `string`. Classes and structs satisfy them by writing `implements`.
- Type arguments of a type are always written (`new Box<int>(1)`); only function calls infer them.
- A static field of a generic class exists once per instantiation.
- Instantiation is limited to a nesting depth of 32 to stop `f<T>` calling `f<T[]>` forever.
