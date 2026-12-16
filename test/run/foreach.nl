class Item { public int n; public constructor(int n) { this.n = n; } }
int[] xs = [1, 2, 3, 4];
int sum = 0;
for (int x in xs) { sum += x; }
print(sum);
for (var s in ["a", "b"]) { print(s); }
for (char c in "hey") { print(c); }
int[2][] grid = [[1, 2], [3]];
for (var row in grid) { for (var v in row) { print(v); } }
for (int x in xs) {
    if (x == 2) { continue; }
    if (x == 4) { break; }
    print("x=", x);
}
Item[] items = [new Item(5), new Item(6)];
for (Item it in items) { it.n *= 10; }
for (var it in items) { print(it.n); }
func total(int[] values) -> int { var t = 0; for (var v in values) { t += v; } return t; }
print(total([7, 8, 9]));
try { for (var v in xs) { if (v == 3) { throw `stop at ${v}`; } } } catch (string e) { print(e); }
