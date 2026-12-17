class A {
    public static int n = 1;
    public static final int MAX = 5;
    private static int hidden = 0;
    public int x;
    public static string name;
    public static A shared;
    public static func make() -> A { return A { x: this.x }; }
    public func inst() { }
}
A.MAX = 6;
print(A.missing, A.hidden);
A.none();
A.inst();
A a = A { x: 1 };
a.make();
print(a.n);
