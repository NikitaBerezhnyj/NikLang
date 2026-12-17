var a = switch (1) { case 1: 2, case 2, 3: 4, default: 5 };
int b = switch (a) { default: 7, };
print(switch (b) { case 7: "x", default: "y" });
