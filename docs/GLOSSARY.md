# NikLang

A statically typed, compiled programming language with a garbage collector. The compiler is written in C++, emits LLVM IR as text and builds executables with clang and a C compiler. These are the terms the language and its documentation use.

## Types

**Class**:
A reference type: `Point q = p;` makes `q` and `p` the same object. Members are private unless marked.
_Avoid_: object type, record

**Struct**:
A value type: assignment, passing and returning copy it, and it is stored inline in a **List** or **Array**. It cannot extend or be extended.
_Avoid_: value class, record

**Interface**:
A list of public method signatures that a **Class** or **Struct** promises to provide with `implements`. An interface may extend other interfaces.
_Avoid_: trait, protocol

**Nullable type**:
`T?`, a type whose value may be `null`. A plain `T` is never `null`.
_Avoid_: optional, Option

**Array**:
A fixed-length sequence whose length is part of the type, `int[3]`.
_Avoid_: tuple

**List**:
A growable sequence, `int[]`, with `push` and `pop`.
_Avoid_: vector, dynamic array

## Generics

**Type parameter**:
A name such as `T` declared on a function, **Class**, **Struct** or **Interface** and standing for a type chosen later.

**Type argument**:
The concrete type that replaces a **Type parameter** at one use: `int` in `Box<int>`.

**Bound**:
The **Interface** a **Type parameter** must satisfy, written `T extends Comparable<T>`.
_Avoid_: constraint

**Monomorphization**:
Compiling one copy of a generic for each distinct set of **Type arguments** it is used with.
_Avoid_: instantiation (the act of using it), erasure

## Function values

**Function value**:
A value of a function type such as `func(int) -> int`: a named function, a **Lambda** or a **Closure**.

**Lambda**:
An unnamed function written inline, `(x) => x * 2`.
_Avoid_: anonymous function, arrow function

**Closure**:
A **Lambda** that uses variables of the function around it and keeps them alive.

## Programs and libraries

**Module**:
One `.nl` file. Only what is marked `export` is visible to the files that import it.
_Avoid_: package, unit

**Standard library**:
The modules imported as `std/<name>` for what is not part of the language: the operating system, files, time, random numbers, math. Written in NikLang and embedded in the compiler.

**Prelude**:
The part of the language written in NikLang in `lib/prelude.nl` and always loaded: `Map`, `Set`, the list methods, assertions. A declaration with the same name in the user's file shadows it. See ADR 0004.
_Avoid_: core library, builtins module

**Built-in**:
Anything usable without an import: the **Prelude**, `print` and the other functions and methods of the runtime and compiler.

**Extern function**:
A function declared with `extern func` that is implemented in C by the runtime. It is the one place where memory safety ends.

**Catchable error**:
A failure the program can handle with `try` and `catch`: a thrown value, or a runtime error such as an index out of range, an integer overflow or a stack overflow.

**Collector**:
The garbage collector in the runtime that reclaims blocks nothing can reach. See ADR 0001.

## Compiler development

**Test file**:
A file named `*.test.nl` holding `test "name" { }` blocks; the only place such blocks may appear and the only kind of file `niklang test` runs.

**Golden test**:
A CTest test that runs `niklang` on a file from `test/` and compares its whole output with a stored expectation.

**Development flag**:
A compiler option for testing the compiler itself (`--dump-tokens`, `--dump-ast`, `--plain-diagnostics`). Not part of the stable command line.
