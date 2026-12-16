import { helper } from "./util.nl";

export const float SCALE = 2.5;
export const int[] LIMITS = [1, 2, 3];

export class Point {
    public float x;
    public float y;
    public func scaled() -> float { return helper(this.x) * SCALE + this.y; }
}

export func distance(Point a, Point b) -> float {
    return helper(a.x - b.x) + helper(a.y - b.y);
}

float hidden = 7;
func privateHelper() -> float { return hidden; }
export func peek() -> float { return privateHelper(); }
