class Point {
    public float x;
    public float y;
    public constructor() { this.x = 0; this.y = 0; }
    public constructor(float v) { this.x = v; this.y = v; }
    public constructor(float x, float y) { this.x = x; this.y = y; }
    public constructor(string text) { this.x = toFloat(text); this.y = 0; }
}

class Point3 extends Point {
    public float z;
    public constructor() { super(); this.z = 0; }
    public constructor(string text) { super(text); this.z = 9; }
    public constructor(float x, float y, float z) { super(x, y); this.z = z; }
}

print(new Point().x, " ", new Point(2).y, " ", new Point(1, 2).y, " ", new Point("3.5").x);
Point3 p = new Point3(1, 2, 3);
print(p.x, p.y, p.z, " ", new Point3().z, " ", new Point3("4").x, new Point3("4").z);
