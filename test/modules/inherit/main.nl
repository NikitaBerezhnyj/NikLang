import { Shape, Rect } from "./shapes.nl";

class Square extends Rect {
    public constructor(int side) { super(side, side); }
    public override func label() -> string { return "square of " + super.label(); }
}

class Circle implements Shape {
    int r;
    public constructor(int r) { this.r = r; }
    public func area() -> int { return 3 * this.r * this.r; }
}

Shape[] shapes = [new Rect(2, 3), new Square(4), new Circle(2)];
var total = 0;
for (var i = 0; i < shapes.len(); i++) { total += shapes[i].area(); }
print(total);
Rect r = new Square(5);
print(r.label(), " ", r.area());
