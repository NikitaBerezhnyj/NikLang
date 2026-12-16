import { Point, distance, SCALE, LIMITS, peek } from "./geometry.nl";
import { helper } from "./util.nl";
import { sqrt, PI, max } from "std/math";

func counter() -> int { return 99; }

Point a = Point { x: 3, y: 4 };
Point b = Point { x: 0, y: 0 };
print(distance(a, b), " ", a.scaled(), " ", SCALE);
print(helper(-2), " ", counter(), " ", peek());
LIMITS.push(4);
print(LIMITS, " ", LIMITS.len());
print(sqrt(16), " ", max(PI, 3), " ", PI);
