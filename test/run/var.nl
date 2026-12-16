class Box { public int w; }
var n = 5;
var ratio = n * 1.5;
var name = "var";
var flag = n > 3;
var letter = 'x';
var xs = [1, 2, 3];
var box = Box { w: 4 };
const var LIMIT = 10;
var shown = `${name}: ${n} ${ratio} ${flag} ${letter} ${xs} ${box.w} ${LIMIT}`;
print(shown);
for (var i = 0; i < xs.len(); i++) { n += xs[i]; }
print(n);
