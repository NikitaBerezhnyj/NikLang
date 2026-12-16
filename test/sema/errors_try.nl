int x = 1;
throw 5;
try { x = 2; } catch (int e) { print(e); }
try { x = 3; } catch (string x) { print(x); }
try { x = 4; } catch (string e) { string x = e; }
func f() -> int { try { return 1; } finally { return 2; } }
func g() { for (int i = 0; i < 2; i++) { try { x = 5; } finally { break; } } }
func h() { while (true) { try { x = 6; } finally { while (true) { break; } } } }
func noReturn() -> int { throw "always"; }
func partial() -> int { try { return 1; } catch (string e) { print(e); } }
func full() -> int { try { return 1; } catch (string e) { throw e; } }
