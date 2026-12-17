export abstract class A { public final int x; public abstract func f() -> int; public final func g() { } }
final class B extends A { public override final func f() -> int { return 1; } }
interface I extends J, K { func m(); }
