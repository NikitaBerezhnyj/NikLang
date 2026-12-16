class A { }
class B extends A { }
interface I { }
func f() { throw null; }
func g() { throw 5; }
func h() { throw new A(); }
try { } catch (A e) { } catch (B e) { }
try { } catch (A e) { } catch (A e) { }
try { } catch (string e) { } catch (string e) { }
try { } catch (B e) { } catch (A e) { } catch (string s) { }
try { } catch (int e) { }
try { } catch (Missing e) { }
try { } catch (I e) { }
try { } catch (string e) { string e2 = e; print(e2); } catch (B e) { print(e); }
