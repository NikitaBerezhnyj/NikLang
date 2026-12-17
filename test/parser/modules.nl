import { Point, distance as dist } from "./geometry.nl";
import { sqrt } from "std/math";
export const float PI = 3.14;
export class Box { int w; }
export func area(Box b) -> int { return b.w * b.w; }
extern func cos(float x) -> float;
export extern func sin(float x) -> float;
int hidden = 1;
