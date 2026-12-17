enum Color { Red, Green, Blue }
Color c = Color.Red;
int n = 1;
var a = switch (n) { case 1: 10, case 2: 20 };
var b = switch (c) { case Color.Red: 1, case Color.Green: 2 };
var d = switch (n) { case 1: 1, case 1: 2, default: 3 };
var e = switch (n) { case 1: 1, default: "x" };
var f = switch (n) { case "a": 1, default: 2 };
var g = switch (1.5) { default: 1 };
var h = switch (n) { default: null };
int i = switch (n) { default: "no" };
