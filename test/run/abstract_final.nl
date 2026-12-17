interface Named { func name() -> string; }

abstract class Shape implements Named {
    public final int sides;
    public constructor(int sides) { this.sides = sides; }
    public abstract func area() -> float;
    public abstract func name() -> string;
    public final func describe() -> string { return `${this.name()} with ${this.sides} sides, area ${this.area()}`; }
}

class Square extends Shape {
    private float side;
    public constructor(float side) { super(4); this.side = side; }
    public override func area() -> float { return this.side * this.side; }
    public override final func name() -> string { return "square"; }
}

final class Triangle extends Shape {
    private float b;
    private float h;
    public constructor(float b, float h) { super(3); this.b = b; this.h = h; }
    public override func area() -> float { return this.b * this.h / 2; }
    public override func name() -> string { return "triangle"; }
}

Shape[] shapes = [new Square(2), new Triangle(3, 4)];
for (Shape s in shapes) { print(s.describe()); }
Named n = shapes[0];
print(n.name());
