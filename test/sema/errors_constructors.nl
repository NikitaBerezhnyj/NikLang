class Plain { public int x; }
class Two {
    public constructor() { }
    public constructor(int a) { }
    public constructor(int b) { }
}
class Mixed {
    public constructor(int a, float b) { }
    public constructor(float a, int b) { }
}
class Hidden { constructor() { } }
class Pair {
    int a;
    public constructor(int a, string b) { this.a = a; return 1; }
}
Plain p = new Plain();
Pair q = Pair { a: 1 };
Pair r = new Pair(1);
Pair s = new Pair("x", 2);
Hidden h = new Hidden();
Unknown u = new Unknown(1);
print(new Pair(1, "b").a);
Mixed m = new Mixed(1, 2);
Mixed n = new Mixed("a", 2);
Two t = new Two(1, 2);
