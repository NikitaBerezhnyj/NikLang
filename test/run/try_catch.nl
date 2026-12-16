func log(string s) { print(s); }
func three() -> int { return two() + 1; }
func two() -> int { return one() + 1; }
func one() -> int { throw "deep"; }

try { print("body"); } catch (string e) { print("never"); }
try { print(three()); } catch (string e) { print("caught ", e); }
try { int x = 1 + toInt("abc"); print("skipped"); } catch (string e) { print(e); }
try { print(5 / 0); } catch (string e) { print(e); }
try { print(5 % 0); } catch (string e) { print(e); }
try { int[] xs = [1]; xs[3] = 1; } catch (string e) { print(e); }
try { print(substring("abc", 2, 5)); } catch (string e) { print(e); }

int[] xs = [0];
func fail() -> int { throw "no store"; }
try { xs[0] = fail(); } catch (string e) { print(e, " ", xs[0]); }

try { try { throw "inner"; } catch (string e) { throw e + "!"; } } catch (string e) { print("outer got ", e); }
try { throw "a"; } catch (string e) { print("first ", e); } print("after");

try { try { throw "x"; } finally { log("cleanup"); } } catch (string e) { print("then ", e); }

func early() -> int
{
    try { return 1; } finally { print("fin"); }
}
print(early());

for (int i = 0; i < 3; i++)
{
    try
    {
        if (i == 1) { continue; }
        if (i == 2) { break; }
        print("loop ", i);
    }
    finally { print("fin ", i); }
}

try { throw "in catch"; } catch (string e) { print("c ", e); } finally { print("f"); }
try { try { throw "boom"; } catch (string e) { throw "again"; } finally { print("inner finally"); } }
catch (string e) { print("outer ", e); }

func nested() -> int
{
    try { try { return 5; } finally { print("a"); } } finally { print("b"); }
}
print(nested());
func onlyThrows() -> int { throw "unused"; }
int n = 7;
print(n / 2, " ", n % 4, " ", 7.0 / 2);
try { print(toInt("1") + toInt("x")); } catch (string e) { print(e); } finally { print("done"); }
throw "fatal";
print("unreachable");
