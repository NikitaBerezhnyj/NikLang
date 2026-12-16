try { throw "a" + "b"; }
catch (string e) { print(e); }
finally { print("done"); }
try { x = 1; } finally { x = 2; }
try { x = 1; } catch (string e) { }
