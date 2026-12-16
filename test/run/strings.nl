string first = "Hello";
string name = "Світ";
string greeting = first + ", " + name + "!";
print(greeting);
greeting += "?";
print(greeting);

int n = 3;
float ratio = 1.5;
bool ok = true;
char c = 'x';
print(`n = ${n}, ratio = ${ratio}, ok = ${ok}, c = ${c}`);
print(`sum: ${n + 4} and ${toString(n) + "!"}`);
print(`nested: ${`inner ${n}`}!`);
print(`braces: ${first == "Hello" && n > 2}`);
print(`escapes: \${not interpolated} \` tick`);
print(``);

print("hello".len(), " ", "".len(), " ", (first + first).len());
print(substring("abcdef", 2, 3), "|", substring("abc", 3, 0), "|");
print(indexOf("hello", "ll"), " ", indexOf("hello", "z"));
print(repeat("ab", 3), "|", repeat("x", 0), "|");

func shout(string s) -> string { return `${s}!`; }
print(shout("hey"));

string acc = "";
for (int i = 0; i < 3; i++) { acc += `${i},`; }
print(acc);
print("apple" < "banana", " ", "b" > "apple", " ", "a" <= "a", " ", "abc" >= "abd", " ", "" < "a", " ", "ab" < "a");
print("x" == "x", " ", "x" != "x");
