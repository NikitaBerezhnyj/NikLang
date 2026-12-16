class Point {
    float x;
    float y;

    func length() -> float { return this.x * this.x + this.y * this.y; }
    func moveBy(float dx) { this.x += dx; }
    func withX(float nx) -> Point { return Point { x: nx, y: this.y }; }
}

class Person {
    string name;
    int[] scores;
    Point home;
    func describe() -> string { return `${this.name} has ${this.scores.len()} scores`; }
}

class Node {
    int value;
    Node next;
}

Point p = Point { x: 3, y: 4 };
print(p.length(), " ", p.x);
p.moveBy(1);
p.y = p.y * 2;
p.x++;
print(p.x, " ", p.y);
Point q = p;
q.x = 100;
print(p.x);
print(p.withX(7).x, " ", p.x);

Person nobody = Person {};
print(nobody.name.len(), nobody.scores.len(), " ", nobody.home == null);
nobody.scores.push(9);
nobody.name = "Ann";
print(nobody.describe());

Point[] points = [p, Point { x: 1, y: 2 }];
points[1].x = 50;
print(points[1].x, " ", points.len());
Point[2] fixed;
print(fixed[0] == null, " ", p == q, " ", p == points[1], " ", p != null);

Node list = Node { value: 1, next: Node { value: 2, next: Node { value: 3 } } };
int total = 0;
Node cursor = list;
while (cursor != null) { total += cursor.value; cursor = cursor.next; }
print("total ", total);

try { print(list.next.next.next.value); } catch (string e) { print("caught ", e); }
try { nobody.home.moveBy(1); } catch (string e) { print("caught ", e); }
try { Point missing; print(missing.x); } catch (string e) { print("caught ", e); }
const Point fixedRef = p;
fixedRef.x = 1;
print(fixedRef.x, " ", p.x);
func make(float v) -> Point { return Point { x: v }; }
print(make(2.5).x);
