string s = "Привіт";
print(s.len());
print(s[0], s[5]);
print(substring(s, 1, 3));
print(indexOf("добрий день", "день"));
print("héllo, 世界 😀".len());
char c = 'ї';
print(c);
char[] letters = ['а', 'я', '😀'];
print(letters);
print(`[${c}]`);
string t = "";
for (int i = 0; i < s.len(); i++) {
    t += `${s[i]}-`;
}
print(t);
switch (c) {
    case 'a': { print("latin"); }
    case 'ї': { print("cyrillic"); }
    default: { print("other"); }
}
print('a' == 'я', c == 'ї');
print(repeat("ж", 3));
string маленька = "змінна з кирилицею";
print(маленька);
try {
    print(s[6]);
} catch (string e) {
    print(e);
}
