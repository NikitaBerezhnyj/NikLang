import { Square } from "./shapes.nl";

class Square2 {
    public int side;
    public constructor(int side) { this.side = side + 1; }
}

var a = new Square(3);
var b = new Square2(3);
print(a.area(), " ", b.side);
