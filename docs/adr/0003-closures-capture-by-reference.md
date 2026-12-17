# A closure captures variables by reference, and a function value is one heap block

A lambda sees the variables it captured, not copies: two closures made in the same scope share them, and a change made by one is seen by the other and by the enclosing function, as in C# and JavaScript. A captured local lives in a heap box so it outlives its frame. A function value, whether a named function, a lambda or a closure, is one block `[code pointer, captured boxes...]` and a call passes the block as a hidden first argument. A named function uses a static block and allocates nothing.

## Considered Options

- **Capture by value** (Rust `move`, C++ `[=]`): a counter closure that increments a captured variable would silently change a copy. Surprising in a language where variables are mutable by default.
- **Separate code pointer and environment pointer** (fat pointer): a function value is two words and every list of functions or field of function type doubles in size. Rejected for the single block, which the conservative collector already scans like any `words` block.

## Consequences

- The `for (var x in xs)` variable is new in every iteration, so closures made in the loop capture different variables. The variable of a C-style `for (int i = 0; ...)` is one variable for the whole loop, as in C#.
- Function values cannot be compared with `==`.
- A closure keeps everything it captured alive until the closure itself is unreachable.
