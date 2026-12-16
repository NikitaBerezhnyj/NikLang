int total = 0;
float ratio = 1;

total += 2;
ratio += total;
ratio *= 2;
print("total: ", total, ratio, true, 'c');
print(toString(total) == "2");

for (int i = 0; i < 3; i++) { total += i; }
for (int i = 0; i < 3; i++) { total += i; }

if (total > 1 && !(ratio < 0.5)) { int inner = 1; total += inner; }
elif (total == 0) { }
else { int inner = 2; total += inner; }

func isEven(int n) -> bool {
    if (n == 0) { return true; }
    return isOdd(n - 1);
}

func isOdd(int n) -> bool {
    if (n == 0) { return false; } else { return isEven(n - 1); }
}

func Pick(float x) -> float {
    return total;
}

print(isEven(10), Pick(1));
int parsed = toInt(input()) + toInt("7");
float half = parsed / 2;
