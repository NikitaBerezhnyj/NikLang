enum Color { Red, Green, Blue }

func label(int n) -> string {
    return switch (n) { case 0: "zero", case 1, 2, 3: "few", default: "many" };
}

func hex(Color c) -> int {
    return switch (c) { case Color.Red: 255, case Color.Green: 65280, case Color.Blue: 16711680 };
}

func find(string key) -> int? {
    return switch (key) { case "a": 1, case "b": null, default: 3 };
}

print(label(0), " ", label(2), " ", label(99));
print(hex(Color.Green), " ", hex(Color.Blue));
float f = switch (true) { case true: 1, default: 2.5 };
print(f);
var area = switch ('x') { case 'x': 2 * 3, default: 0 } + 1;
print(area, " ", find("a") ?? -1, " ", find("b") ?? -1, " ", find("z") ?? -1);
string[] names = [switch (1) { case 1: "one", default: "?" }];
print(names);

class Shape { public int sides; }
class Square extends Shape { }
class Triangle extends Shape { }
func make(int k) -> Shape {
    return switch (k) { case 1: Square { sides: 4 }, default: Triangle { sides: 3 } };
}
print(make(1).sides, make(2).sides);
