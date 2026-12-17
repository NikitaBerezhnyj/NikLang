class Counter {
    public static int created = 0;
    public static final string PREFIX = "c";
    public static string[] log = [];
    private int id;

    public constructor() {
        Counter.created += 1;
        this.id = Counter.created;
        Counter.log.push(`${Counter.PREFIX}${this.id}`);
    }

    public func number() -> int { return this.id; }
    public static func make() -> Counter { return new Counter(); }
    public static func twice(int x) -> int { return x * 2; }
    public static func total() -> int { return Counter.twice(Counter.created); }
}

class Sub extends Counter {
    public constructor() { super(); }
}

Counter a = Counter.make();
Counter b = new Counter();
Sub c = new Sub();
print(Counter.created, " ", Sub.created, " ", Counter.total(), " ", b.number());
print(Counter.log, " ", Counter.PREFIX);
Counter.created = 10;
print(Counter.total());
