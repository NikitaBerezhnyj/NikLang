func f() -> int { throw "boom"; }
try { print("x: ", f()); } catch (string e) { print("caught ", e); }
