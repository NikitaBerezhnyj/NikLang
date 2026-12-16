enum Color { Red, Green, Blue }
enum Other { X }
Color c = Color.Red;
match (c) {
    Color.Red => { }
    Color.Green => { }
}
match (c) {
    Color.Red, Color.Red => { }
    Other.X => { }
    1 => { }
    else => { }
}
match (1.5) { 1 => { } }
match ([1]) { else => { } }
match (5) {
    1 => { int x = 1; }
    1 => { }
    "a" => { }
    2 => { int x = 2; }
}
func f(Color col) -> int {
    match (col) {
        Color.Red => { return 1; }
        else => { }
    }
}
func g(Color col) -> int {
    match (col) {
        Color.Red => { return 1; }
        Color.Green, Color.Blue => { return 2; }
    }
}
match (undefinedName) { 1 => { } }
