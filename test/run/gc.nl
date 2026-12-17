class Node {
    public Node? next;
    public string name;
}

string keep = "kept " + toString(42);
int peak = 0;
int[][] table = [[1, 2], [3, 4]];

func churn(int rounds) -> int {
    int total = 0;
    for (int i = 0; i < rounds; i++) {
        string s = repeat("x", 1000) + toString(i);
        int[] numbers = [i, i + 1, i + 2];
        total += s.len() + numbers.len();
        if (memoryUsed() > peak) { peak = memoryUsed(); }
    }
    return total;
}

func makeCycle() -> void {
    Node a = Node { name: "a" };
    Node b = Node { name: "b" };
    a.next = b;
    b.next = a;
}

Node head = Node { name: "head" };
head.next = Node { name: "second" };

print(churn(20000));
for (int i = 0; i < 20000; i++) { makeCycle(); }
gc();
print(keep, " ", table, " ", head.name, " ", head.next?.name);
print(memoryUsed() < 1000000, " ", peak < 4000000);

string[] words = [];
for (int i = 0; i < 5000; i++) { words.push("word" + toString(i)); }
gc();
print(words.len(), " ", words[4999], " ", words[0]);
