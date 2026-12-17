interface Named { func name() -> string; }
interface Aged { func age() -> int; }
interface Person extends Named, Aged { func describe() -> string; }

class Student implements Person {
    public func name() -> string { return "Ann"; }
    public func age() -> int { return 20; }
    public func describe() -> string { return "student"; }
}

Person p = Student {};
Named n = p;
print(p.name(), " ", p.age(), " ", p.describe(), " ", n.name());
