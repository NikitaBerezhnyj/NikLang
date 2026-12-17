class Node {
    public int value;
    public Node? next;
    public func describe() -> string { return `node ${this.value}`; }
    public func toString() -> string { return this.describe(); }
}

func find(Node? start, int wanted) -> Node? {
    Node? cursor = start;
    while (cursor != null) {
        if (cursor.value == wanted) { return cursor; }
        cursor = cursor.next;
    }
    return null;
}

func lookup(string key) -> int? {
    if (key == "one") { return 1; }
    if (key == "pi") { return 3; }
    return null;
}

func half(int? n) -> float? {
    if (n == null) { return null; }
    return n / 2.0;
}

func firstChar(string? text) -> string {
    if (text == null) { return "<none>"; }
    return text;
}

func bail(Node? n) -> int {
    if (n == null) { return -1; }
    return n.value + 100;
}

Node list = Node { value: 1, next: Node { value: 2, next: Node { value: 3 } } };
print(find(list, 2)?.value, " ", find(list, 9)?.value, " ", find(list, 3)?.describe());
print(find(list, 9));
print(find(list, 3));
print(lookup("one"), " ", lookup("two"), " ", lookup("pi") ?? 0, " ", lookup("zzz") ?? -1);
print(half(lookup("pi")), " ", half(null));
print(firstChar("hi"), " ", firstChar(null));
print(bail(list), " ", bail(null));

int? count = null;
print(count, " ", count == null, " ", count != null);
count = 5;
print(count, " ", count == null, " ", count + 1);
count = null;
print(count ?? 7);

string? name = null;
name = "Ann";
print(name.len(), " ", name);
print(list.next?.next?.next?.value ?? 0);

int?[] slots = [1, null, 3];
print(slots, " ", slots[1] == null, " ", slots[2] ?? 0);
slots[1] = 9;
print(slots);
string?[] words = ["a", null];
print(words);
float? ratio = 1;
bool? flag = true;
char? letter = 'ї';
print(ratio, " ", flag, " ", letter);

int? maybe = 4;
if (maybe != null && maybe > 3) { print("big ", maybe); }
if (maybe == null || maybe < 3) { print("unexpected"); } else { print("not small ", maybe); }

Node? head = null;
head = list;
print(head.value);
int[]? numbers = null;
print(numbers == null, " ", numbers?.len() ?? 0);
