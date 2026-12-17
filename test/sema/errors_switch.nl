enum Color { Red, Green, Blue }
enum Other { X }
Color c = Color.Red;
switch (c) {
    case Color.Red: { }
    case Color.Green: { }
}
switch (c) {
    case Color.Red, Color.Red: { }
    case Other.X: { }
    case 1: { }
    default: { }
}
switch (1.5) { case 1: { } }
switch ([1]) { default: { } }
switch (5) {
    case 1: { int x = 1; }
    case 1: { }
    case "a": { }
    case 2: { int x = 2; }
}
func f(Color col) -> int {
    switch (col) {
        case Color.Red: { return 1; }
        default: { }
    }
}
func g(Color col) -> int {
    switch (col) {
        case Color.Red: { return 1; }
        case Color.Green, Color.Blue: { return 2; }
    }
}
switch (undefinedName) { case 1: { } }
