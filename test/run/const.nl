const int LIMIT = 3;
const float RATE = 0.5;
const string NAME = "const";
const int[] ITEMS = [1, 2];
ITEMS.push(LIMIT);
func area(int side) -> int { const int factor = 2; return side * side * factor; }
print(NAME, " ", LIMIT * RATE, " ", ITEMS, " ", area(LIMIT));
for (int i = 0; i < LIMIT; i++) { const int doubled = i * 2; print(doubled); }
