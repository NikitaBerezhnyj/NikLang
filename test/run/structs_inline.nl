interface Shape { func area() -> float; }

struct Vec implements Shape {
    public float x;
    public float y;
    public func area() -> float { return this.x * this.y; }
}

struct Tag {
    public string name;
    public Vec size;
    public int[] marks;
}

class Holder {
    public Vec origin;
    public Tag tag;
    public int id;
}

struct Line implements Shape {
    public Vec from;
    public Vec to;
    public func area() -> float { return (this.to.x - this.from.x) * (this.to.y - this.from.y); }
}

Holder h = Holder { id: 7, origin: Vec { x: 1, y: 2 }, tag: Tag { name: "t", size: Vec { x: 3, y: 4 }, marks: [1] } };
Vec o = h.origin;
o.x = 99;
h.tag.size.y = 40;
h.origin.x += 5;
print(h.origin.x, " ", o.x, " ", h.tag.size.y, " ", h.tag.name, h.id, h.tag.marks);

Vec[3] fixed;
fixed[1].x = 2;
fixed[2] = Vec { x: 5, y: 6 };
print(fixed[0].x, fixed[1].x, fixed[2].y, " ", fixed.len());

Vec[] list = [];
for (int i = 0; i < 100; i++) { list.push(Vec { x: i, y: 1 }); }
float total = 0;
for (Vec v in list) { total += v.x; }
print(total, " ", list.len(), " ", list[99].x);
list[5].y = 50;
print(list[5].area(), " ", list.pop().x);

Tag[2] tags;
tags[1].name = "second";
print(`[${tags[0].name}] ${tags[1].name} ${tags[0].size.x}`);

func pick(bool b) -> Vec? {
    if (b) { return Vec { x: 2, y: 3 }; }
    return null;
}
Vec? maybe = null;
print(maybe == null, " ", maybe?.x ?? -1);
maybe = Vec { x: 2, y: 3 };
if (maybe != null) { print(maybe.x, " ", maybe.area()); }
Vec? other = pick(true);
print(other?.area() ?? 0, " ", (other ?? Vec { x: 0, y: 0 }).y);

Shape s = Line { from: Vec { x: 0, y: 0 }, to: Vec { x: 2, y: 5 } };
Shape t = Vec { x: 3, y: 3 };
print(s.area(), " ", t.area());
Vec[] many = [Vec { x: 1, y: 1 }, Vec { x: 2, y: 2 }];
gc();
print(many[1].x, " ", memoryUsed() > 0);
