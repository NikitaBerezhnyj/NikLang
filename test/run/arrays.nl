print(early());
int[] g = [1];
func early() -> int { return len(g); }

int[3] a = [1, 2, 3];
int[] xs = [10, 20];
push(xs, 30);
print(a, " ", xs, " ", len(a), " ", len(xs));
a[1] = 7;
a[2] += 5;
a[0]++;
print(a);

int[] alias = xs;
push(alias, 40);
print(xs, " ", len(xs));
print(pop(xs), " ", xs);

float[] fs = [1, 2.5];
print(fs);
string[2] names;
print(names, "|", len(names[0]));
bool[2] flags;
print(flags);
int[1][] empty;
print(empty);

int[2][3] m;
m[1][2] = 5;
print(m);
int[][] jagged = [[1], [2, 3]];
push(jagged[0], 9);
print(jagged, " ", jagged[1][1]);

int[] grown = [0];
func grow() -> int
{
    for (int i = 0; i < 100; i++) { push(grown, i); }
    return 7;
}
grown[0] = grow();
print(grown[0], " ", len(grown));

string word = "hello";
print(word[0], word[4]);
char[] letters = ['a', 'b'];
print(letters, " ", ["x", "y"]);
print(`list: ${xs}, first: ${xs[0]}`);

func sum(int[] values) -> int
{
    int total = 0;
    for (int i = 0; i < len(values); i++) { total += values[i]; }
    return total;
}
func fill(int[3] target) { target[0] = 99; }
print(sum([1, 2, 3, 4]), " ", sum(xs));
fill(a);
print(a);
