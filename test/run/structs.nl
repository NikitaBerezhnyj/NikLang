struct Point {
    public float x;
    public float y;

    public func length() -> float { return this.x * this.x + this.y * this.y; }
    public func moveBy(float dx) { this.x += dx; }
    public func toString() -> string { return `(${this.x}, ${this.y})`; }
}

struct Person {
    public string name;
    public int age;
}

func shift(Point p) -> Point {
    p.x = p.x + 100;
    return p;
}

Point p = Point { x: 1, y: 2 };
Point q = p;
q.x = 50;
print(p, " ", q);
Point r = shift(p);
print(p, " ", r);
p.moveBy(3);
print(p, " ", p.length());
print(p == Point { x: 4, y: 2 }, " ", p != q, " ", Point { x: 1, y: 1 } == Point { x: 1, y: 1 });
Point origin;
print(origin);
Person who;
print(`[${who.name}] ${who.age}`);
Person ann = Person { name: "Ann", age: 30 };
Person copy = ann;
copy.name = "Bob";
print(ann.name, " ", copy.name);
struct Money {
    public int cents;
    public constructor(int dollars, int cents) { this.cents = dollars * 100 + cents; }
    public func plus(Money other) -> Money { return new Money(0, this.cents + other.cents); }
}
Money m = new Money(1, 50).plus(new Money(2, 75));
print(m.cents);
