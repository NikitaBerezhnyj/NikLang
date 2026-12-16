interface WithField { int x; func f(); }
interface WithBody { func f() { } }
interface Ok { func g(int a) -> int; }
class C extends { }
class D implements { }
class E { override int x; }
super.f();
var y = super;
