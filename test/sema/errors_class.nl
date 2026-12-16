class A { public int x; public func f() -> int { return this.x; } public func g() { this = this; } }
class A { public int y; }
class B { public Missing m; public func h(Nope n) { } }
func bad(Zed z) { }
A a = A { y: 1 };
A b = A { x: "s" };
A c = A { x: 1, x: 2 };
Missing d = Missing { };
print(a.zzz);
print(a.f);
a.nothing();
a.f(1);
int n = 5;
print(n.x);
print(a);
print([a]);
print(`${a}`);
A[2] arr;
print(arr);
print(null);
int bad2 = null;
print(a == 1);
print(this.x);
int this = 3;
int[] ints = [null];
