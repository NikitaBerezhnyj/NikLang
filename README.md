# NikLang

<p align='center'>
  <img src='assets/icon.png' alt='NikLang icon' style="width:50%">
</p>

NikLang is a statically typed, compiled programming language designed for building structured applications. It features a familiar syntax inspired by JavaScript, C#, and Rust, combining procedural programming with modern language design principles.

The compiler translates NikLang source code into native executables using LLVM IR, providing a foundation for platform-independent code generation and compiler optimizations.

## Technologies

- [C++20](https://isocpp.org/) — compiler implementation.
- [LLVM](https://llvm.org/) — intermediate representation (LLVM IR) and native code generation.
- [CMake](https://cmake.org/) — build system and project configuration.
- [Ninja](https://ninja-build.org/) — build execution.
- [CTest](https://cmake.org/cmake/help/latest/manual/ctest.1.html) — automated testing.
- C — lightweight runtime library for built-in functionality.

## Requirements

To build and run NikLang, the following tools are required:

- [C++20 compiler](https://en.cppreference.com/w/cpp/compiler_support.html) — GCC, Clang, or MSVC.
- [CMake](https://cmake.org/download/) — version 3.20 or later.
- [Ninja](https://ninja-build.org/) — build system generator.
- [LLVM](https://releases.llvm.org/) — provides Clang for compiling LLVM IR into native object files.
- Git — for cloning the repository.

**Windows users:** The compiler toolchain must use compatible C/C++ ABIs. For MinGW-based environments, use a compatible LLVM distribution targeting `x86_64-w64-windows-gnu`.

## Running the Project

1. Clone the repository:

```bash
git clone https://github.com/NikitaBerezhnyj/NikLang.git
cd NikLang
```

2. Configure the project:

```bash
cmake -S . -B build -G Ninja
```

3. Build the compiler:

```bash
cmake --build build
```

4. Compile a NikLang source file:

```bash
niklang path/to/program.nl -o program
```

5. Run the generated executable:

```bash
./program
```

### Compiler Options

| Option      | Description                                    |
| ----------- | ---------------------------------------------- |
| `-t`        | Tokenize a source file and display its tokens. |
| `-p`        | Parse a source file and display its AST.       |
| `--emit-ir` | Generate and display LLVM IR.                  |
| `-o <file>` | Compile a source file into an executable.      |

### Testing

Run the test suite using CTest:

```bash
ctest --test-dir build --output-on-failure
```

## License & Contributing

- [License](LICENSE) — project license.
- [Code of Conduct](CODE_OF_CONDUCT.md) — expected behavior for contributors.
- [Contributing Guide](CONTRIBUTING.md) — how to contribute to the project.
- [Security Policy](SECURITY.md) — reporting security vulnerabilities.

## Feedback

If you have suggestions, encounter bugs, or want to discuss the language, please create an issue on [GitHub](https://github.com/NikitaBerezhnyj/NikLang/issues).
