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
- C — lightweight runtime library for built-in functionality, compiled into the compiler binary.
- [GitHub Actions](https://github.com/features/actions) — multi-platform builds and releases.

## A Quick Look

```
func Fib(int n) -> int {
    if (n < 2) { return n; }
    return Fib(n - 1) + Fib(n - 2);
}

for (int i = 0; i < 10; i++) {
    print(`fib(${i}) = ${Fib(i)}`);
}
```

Strings, arrays and lists:

```
int[3] scores = [90, 75, 60];    // fixed length
string[] names = ["Ann", "Bob"]; // a list: grows with push
names.push("Cid");
scores[1] += 5;

for (int i = 0; i < scores.len(); i++) {
    print(`${names[i]}: ${scores[i]}`);
}
print(names, " ", scores);
```

Classes, errors and the standard library:

```
import { sqrt } from "std/math";

class Point {
    public float x;
    public float y;

    public func length() -> float { return sqrt(this.x * this.x + this.y * this.y); }
}

const int LIMIT = 3;

try {
    Point p = Point { x: 3, y: 4 };
    print(p.length());
    if (p.length() > LIMIT) { throw "too far"; }
} catch (string e) {
    print("error: ", e);
} finally {
    print("done");
}
```

Inheritance, interfaces and constructors:

```
interface Speaker { func speak() -> string; }

class Animal implements Speaker {
    protected string name;
    public constructor(string name) { this.name = name; }
    public func speak() -> string { return "..."; }
    public func intro() -> string { return this.name + " says " + this.speak(); }
}

class Dog extends Animal {
    public constructor(string name) { super(name); }
    public override func speak() -> string { return "woof"; }
}

Animal pet = new Dog("Rex");
print(pet.intro());
```

Enums, `switch` and `for`-`in`:

```
enum Light { Red, Yellow, Green }

func advice(Light light) -> string {
    switch (light) {
        case Light.Red: { return "stop"; }
        case Light.Yellow: { return "slow down"; }
        case Light.Green: { return "go"; }
    }
}

for (var light in [Light.Red, Light.Green]) {
    print(light, ": ", advice(light));
}
```

Structs, `static`, `abstract`, `final` and `switch` as an expression:

```
struct Point {
    public float x;
    public float y;
    public func moveBy(float dx) { this.x += dx; }
}

Point a = Point { x: 1, y: 2 };
Point b = a;          // a copy
b.moveBy(10);
print(a.x, " ", b.x); // 1 11

abstract class Shape {
    public static int created = 0;
    public abstract func area() -> float;
}

func name(int sides) -> string {
    return switch (sides) { case 3: "triangle", case 4: "square", default: "polygon" };
}
```

A value is never `null` unless its type says so: `Node?`, `int?`, `string?`. A nullable value is read with `?.`, `??` or after a check (`if (n != null) { n.value }`), and integer overflow, runaway recursion and reading a global too early are catchable errors.

Text is Unicode: a string is UTF-8, `len`, `s[i]` and `substring` count characters (`"Привіт".len()` is 6), `char` holds one code point and identifiers may be written in any language. Memory is managed by a garbage collector, so there is nothing to free.

Members are private unless marked `public` or `protected`. Other files are imported by path (`import { Point } from "./geometry.nl";`) and only what is marked `export` is visible to them.

More programs live in [`test/`](test). The grammar is in [`docs/grammar.txt`](docs/grammar.txt), the implementation plan in [`docs/PLAN.md`](docs/PLAN.md) and the list of planned features in [`docs/ROADMAP.md`](docs/ROADMAP.md).

## Requirements

To build and run NikLang, the following tools are required:

- [C++20 compiler](https://en.cppreference.com/w/cpp/compiler_support.html) — GCC or Clang (MSVC is not supported).
- [CMake](https://cmake.org/download/) — version 3.20 or later.
- [Ninja](https://ninja-build.org/) — build system generator.
- [LLVM](https://releases.llvm.org/) — version 15 or later. `clang` must be in `PATH`: the compiler calls it to turn the generated LLVM IR into an object file.
- A C compiler in `PATH` (`cc` on Linux and macOS, `gcc` from MinGW-w64 on Windows) — links the object file with the runtime.
- Git — for cloning the repository.

You need the same tools to _use_ NikLang, including the prebuilt binaries from the [Releases](https://github.com/NikitaBerezhnyj/NikLang/releases) page.

**Windows users:** the compiler emits objects for `x86_64-w64-windows-gnu` and links them with MinGW's `gcc`, so install MinGW-w64 (for example [Strawberry Perl](https://strawberryperl.com/) or [MSYS2](https://www.msys2.org/)) and LLVM, and make sure `gcc` and `clang` are in `PATH`.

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
./build/niklang path/to/program.nl -o program
```

5. Run the generated executable (`program.exe` on Windows):

```bash
./program
```

To build and run in one step, use `./build/niklang path/to/program.nl -r`.

### Compiler Options

Usage: `niklang <file.nl> <option>`

| Option      | Description                                              |
| ----------- | -------------------------------------------------------- |
| `-t`        | Tokenize a source file and display its tokens.           |
| `-p`        | Parse a source file and display its AST.                 |
| `-c`        | Check names and types without generating code.           |
| `--emit-ir` | Generate and display LLVM IR.                            |
| `-r`        | Compile a source file into a temporary executable, run it. |
| `-o <file>` | Compile a source file into an executable.                |

`niklang --version` prints the compiler version.

### Project Structure

```
src/        the compiler
  lexer     source text -> tokens
  parser    tokens -> AST (recursive descent, Pratt parsing for expressions)
  ast       AST nodes and the -p printer
  sema      scopes and type checking, fills in expression types
  codegen   typed AST -> LLVM IR text
  toolchain calls clang and the C compiler to build an executable
runtime/    rt.c, the C runtime (print, input, conversions)
test/       .nl programs with expected output
docs/       grammar, implementation plan, roadmap
VERSION     the version being released
```

Each source file goes through `lexer -> parser -> sema -> codegen -> clang`, and every stage can be inspected with the options above.

### Testing

Run the test suite using CTest:

```bash
ctest --test-dir build --output-on-failure
```

Tests are golden tests: each one runs `niklang` with an option on a file from `test/` and compares the output with the stored expectation (`test/golden/`, `test/run/*.expected`). Programs that read input have a matching `.in` file. `clang` and a C compiler must be in `PATH` for the `run_*` tests.

## Releases

Pushing to `main` starts the [release workflow](.github/workflows/release.yml). It builds and tests the compiler on Linux and Windows, checks that the binary reports the version from `VERSION`, and, if the tag `v<VERSION>` does not exist yet, creates it together with a GitHub release that contains the two archives. Pushes to `dev` and pull requests only build and test.

To publish a new release, change `VERSION` (`MAJOR.MINOR.PATCH`) in the same pull request and merge it into `main`.

## License & Contributing

- [License](LICENSE) — project license.
- [Code of Conduct](CODE_OF_CONDUCT.md) — expected behavior for contributors.
- [Contributing Guide](CONTRIBUTING.md) — how to contribute to the project.
- [Security Policy](SECURITY.md) — reporting security vulnerabilities.

## Feedback

If you have suggestions, encounter bugs, or want to discuss the language, please create an issue on [GitHub](https://github.com/NikitaBerezhnyj/NikLang/issues).
