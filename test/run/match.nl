enum Color { Red, Green, Blue }

func name(Color c) -> string {
    match (c) {
        Color.Red => { return "red"; }
        Color.Green => { return "green"; }
        Color.Blue => { return "blue"; }
    }
}

func size(int n) -> string {
    match (n) {
        0 => { return "none"; }
        1, 2, 3 => { return "few"; }
        else => { return "many"; }
    }
}

print(name(Color.Red), " ", name(Color.Blue), " ", size(0), " ", size(2), " ", size(99));

match ("go") {
    "stop" => { print("stopping"); }
    "go", "run" => { print("moving"); }
    else => { print("unknown"); }
}

char grade = 'b';
match (grade) {
    'a' => { print("top"); }
    'b', 'c' => { print("middle"); }
}

match (3 > 2) {
    true => { print("yes"); }
    false => { print("no"); }
}

const int LIMIT = 5;
for (var i = 4; i < 8; i++) {
    match (i) {
        LIMIT => { print("limit"); continue; }
        7 => { break; }
        else => { print("i=", i); }
    }
}

var calls = 0;
func side() -> int { calls++; return 2; }
match (side()) {
    1 => { print("one"); }
    2 => { print("two"); }
}
print(calls);
