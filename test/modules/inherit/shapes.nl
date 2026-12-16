export interface Shape { func area() -> int; }

export class Rect implements Shape {
    protected int w;
    protected int h;
    public constructor(int w, int h) { this.w = w; this.h = h; }
    public func area() -> int { return this.w * this.h; }
    public func label() -> string { return `rect ${this.w}x${this.h}`; }
}
