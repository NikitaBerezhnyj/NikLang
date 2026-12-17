class Node { public Node? next; public int?[] items; public string[]? names; }
Node? a = null;
int? n = 5;
int?[]? m = null;
func f(Node? x, string? s) -> int? { return x?.next?.items.len() ?? 0; }
print(a?.next, n ?? 1 ?? 2, a?.items[0]);
x = a ?? b || c;
