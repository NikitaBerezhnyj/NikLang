int g = 10;

func fib(int n) -> int {
    if (n < 2) { return n; }
    return fib(n - 1) + fib(n - 2);
}

func bump() { g += 5; }

func sign(float x) -> string {
    if (x > 0) { return "pos"; } elif (x < 0) { return "neg"; } else { return "zero"; }
}

func sideEffect() -> bool { print("side"); return true; }

func early() -> int { return 1; print("dead"); }

print(fib(10));
bump();
print(g);
print(7 / 2, " ", 7 % 3, " ", 7 / 2.0);
print(-g, " ", !true);
float f = 3;
f /= 2;
print(f);
int i = 0;
int old = i++;
print(old, i);
print("a" == "a", " ", "a" != "a");
print(1 < 2 && 2 < 1, " ", 1 < 2 || sideEffect());
print(false && sideEffect());
print(true && sideEffect());
int sum = 0;
for (int k = 1; k <= 4; k++) { for (int m = 1; m <= k; m++) { sum += m; } }
print(sum);
int w = 0;
while (w < 3) { w++; }
print(w);
print(toString(42) == "42", " ", toInt("12") + 1, " ", toFloat("2.5") * 2);
char c = 'x';
print(c, toString(c) == "x");
print(early());
if (true) { int t = 1; print(t); } else { int t = 2; print(t); }
int z;
string s;
float fz;
bool bz;
print(z, "|", s, "|", fz, "|", bz);
print(sign(2.5), " ", sign(-1), " ", sign(0));
print(-f);
