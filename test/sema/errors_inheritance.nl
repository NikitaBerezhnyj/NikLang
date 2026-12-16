interface Shape { func area() -> int; func name() -> string; }
interface Solid { func name() -> string; }
class Base {
    public int v;
    int secret;
    protected int shared;
    public constructor(int v) { this.v = v; }
    public func f() -> int { return this.v; }
    func hidden() -> int { return 1; }
    public func g(int a) -> int { return a; }
}
class NoSuper extends Base { public constructor() { } }
class NoCtor extends Base { public int w; }
class Redefine extends Base { public constructor() { super(1); } public func f() -> int { return 2; } }
class BadOverride extends Base {
    public constructor() { super(1); }
    public override func f() -> string { return ""; }
    override func g(int a) -> int { return a; }
    public override func hidden() -> int { return 2; }
    public override func missing() { }
}
class Dup extends Base { public int v; public constructor() { super(1); } }
class Loop1 extends Loop2 { }
class Loop2 extends Loop1 { }
class Self extends Self { }
class Weird extends Shape { }
class Weirder implements Base { }
class Unknown1 extends Nothing implements Gone { }
class Incomplete implements Shape { public func area() -> string { return ""; } func name() -> string { return ""; } }
class Half implements Shape, Solid { public func area() -> int { return 1; } }
class Sneaky extends Base {
    public constructor() { super(1); }
    public func peek() -> int { return this.secret + this.shared + this.v; }
    public func early() { print(1); super(2); }
}
class Outsider { public func f() -> int { return super.f(); } }
func free() -> int { return super.f(); }
Shape s = new Shape();
Shape t = Shape { };
Base b = new Base(1);
Sneaky sn = new Sneaky();
print(b.shared, b.hidden());
Sneaky wrong = b;
Base fine = sn;
Shape notShape = sn;
Base[] bs = [sn, b];
Sneaky[] ss = bs;
