int total = 0;
for (int i = 0; i < 10; i++) {
    if (i % 2 == 0) { continue; }
    if (i > 7) { break; }
    total += i;
}
print(total);

int n = 0;
while (true) {
    n++;
    if (n < 3) { continue; }
    break;
}
print(n);

for (int a = 0; a < 3; a++) {
    for (int b = 0; b < 3; b++) {
        if (b == 1) { break; }
        print(a, b);
    }
}
