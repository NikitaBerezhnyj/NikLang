class Point {
    public float x;
    public Point[] others;
    public func scale(float k) -> Point { return Point { x: this.x * k }; }
}
Point p = Point { x: 1, others: [] };
Point e = Point {};
Point[] ps = [p, null];
Point[2][] grid;
p.x = p.scale(2).x;
ps[0].others[1].x++;
xs[0] = 1;
if (p == null) { print(1); }
for (Point q = p; q != null; q = null) { }
