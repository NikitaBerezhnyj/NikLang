abstract class A {
    public final int id;
    public abstract func run() -> int;
    public final func stop() { }
    public constructor(int id) { this.id = id; }
    public func change() { this.id = 3; }
}
class NoBody { public abstract func f(); }
class Lazy extends A { public constructor() { super(1); } }
class Over extends A {
    public constructor() { super(1); }
    public override func run() -> int { return super.run(); }
    public override func stop() { }
}
final class Done { }
class More extends Done { }
A a = new A(1);
A b = A { id: 1 };
