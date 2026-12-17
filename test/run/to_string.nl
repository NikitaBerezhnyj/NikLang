class Point {
    public int x;
    public int y;

    public func toString() -> string {
        return `(${this.x}, ${this.y})`;
    }
}

class Named {
    public string name;
    public func toString() -> string { return this.name; }
}

class Dog extends Named {
    public override func toString() -> string { return "dog " + this.name; }
}

Point p = Point { x: 1, y: 2 };
print(p);
print("at ", p, "!");
print(`p = ${p}`);
print(toString(p) + "?");

Named a = Named { name: "plain" };
Named b = Dog { name: "rex" };
print(a, " ", b);
