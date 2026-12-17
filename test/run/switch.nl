enum Color { Red, Green, Blue }

func name(Color c) -> string {
    switch (c) {
        case Color.Red: { return "red"; }
        case Color.Green: { return "green"; }
        case Color.Blue: { return "blue"; }
    }
}

func size(int n) -> string {
    switch (n) {
        case 0: { return "none"; }
        case 1, 2, 3: { return "few"; }
        default: { return "many"; }
    }
}

print(name(Color.Red), " ", name(Color.Blue), " ", size(0), " ", size(2), " ", size(99));

switch ("go") {
    case "stop": { print("stopping"); }
    case "go", "run": { print("moving"); }
    default: { print("unknown"); }
}

char grade = 'b';
switch (grade) {
    case 'a': { print("top"); }
    case 'b', 'c': { print("middle"); }
}

switch (3 > 2) {
    case true: { print("yes"); }
    case false: { print("no"); }
}

const int LIMIT = 5;
for (var i = 4; i < 8; i++) {
    switch (i) {
        case LIMIT: { print("limit"); continue; }
        case 7: { break; }
        default: { print("i=", i); }
    }
}

var calls = 0;
func side() -> int { calls++; return 2; }
switch (side()) {
    case 1: { print("one"); }
    case 2: { print("two"); }
}
print(calls);
