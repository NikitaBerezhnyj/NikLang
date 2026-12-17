export struct Vec {
    public int x;
    public int y;
    public func plus(Vec o) -> Vec { return Vec { x: this.x + o.x, y: this.y + o.y }; }
}
export const Vec UNIT = Vec { x: 1, y: 1 };
