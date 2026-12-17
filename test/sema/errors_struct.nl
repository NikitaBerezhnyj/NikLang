struct Node { public int v; public Node next; }
struct A { public B b; }
struct B { public A a; }
struct Ok { public Ok? next; public int v; }
class Base { }
class FromStruct extends Ok { }
struct Bag { public int[] items; public int? maybe; }
struct Ref { public Base owner; }
struct P { public float x; }
const P fixed = P { x: 1 };
fixed.x = 2;
P a = P { x: 1 };
print(a == P { x: 1 }, Bag { items: [1] } == Bag { items: [1] });
Ref r;
Ok? n = null;
print(n == n);
P p2 = null;
a.y = 3;
interface I { func f(); }
struct J implements I { }
