import { Vec, UNIT } from "./geo.nl";
Vec a = Vec { x: 2, y: 3 };
Vec b = a.plus(UNIT).plus(UNIT);
print(b.x, " ", b.y, " ", a == b, " ", UNIT.x);
