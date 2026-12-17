class Node {
    public int value;
    public Node? next;
}
class Owner {
    public Node node;
    public string label;
}
class Holder {
    public Node node;
    public constructor(Node n) { this.node = n; }
}
class Careless {
    public Node node;
    public constructor() { }
}
func pick() -> int? { return 1; }
Node? a = null;
Node b = null;
int n = null;
int? m = pick();
print(a.value);
print(a.next);
a.value = 1;
int total = m + 1;
int? sum = m + 1;
string s = a?.value;
Node c = a;
Node d = a ?? Node { value: 1 };
int e = m ?? 0;
int f = m ?? "x";
int g = 5 ?? 1;
Owner o = Owner { label: "x" };
Node plain = Node { value: 1 };
Node never = plain?.next;
print(plain?.value);
Node lonely;
Node[2] pair;
Node?[2] pairs;
if (a == null) { print("a is null"); } else { print(a.value); }
if (a != null) { print(a.value); }
print(a.value);
if (a == null) { throw "no node"; }
print(a.value);
m == m;
m == 1;
throw a;
while (a != null) { print(a.value); a = a.next; print(a.value); }
