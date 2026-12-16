# NikLang: what a 1.0 needs

Stages 0-4 (toolchain, lexer, parser, sema, codegen) are done. Order below is a suggestion.

## Core, already planned

- [x] Semantic analysis: scopes, types, int -> float widening, builtins (stage 3)
- [x] LLVM IR codegen and runtime (stage 4)
- [ ] break / continue, `%`, `const`

## Builtins

- `print(a, b, ...)`: any number of arguments of any built-in type, compiler intrinsic
- `input() -> string`, `toInt(string)`, `toFloat(string)`, `toString(any)`
- A failed conversion is a fatal runtime error until try/catch exists

## Needed to write real programs

- [ ] Strings: concatenation, length, indexing, substring, comparison
- [ ] Arrays / lists, then maps
- [ ] Type inference for locals (`let x = 5;`)
- [ ] Errors: try / catch / finally via a runtime error flag checked after calls; runtime errors
      (division by zero, bad conversion, index out of range) become catchable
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
