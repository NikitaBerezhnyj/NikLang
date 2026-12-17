interface A extends B { func a() -> int; }
interface B extends A { func b() -> int; }
class C { }
interface D extends C { }
interface P { func m() -> int; }
interface Q extends P { func m() -> string; }
class Impl implements Q { public func m() -> string { return ""; } }
