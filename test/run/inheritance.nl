interface Speaker { func speak() -> string; }
interface Named { func name() -> string; }

class Animal implements Speaker, Named {
    protected string title;
    int legs;
    public constructor(string title, int legs) { this.title = title; this.legs = legs; }
    public func speak() -> string { return "..."; }
    public func name() -> string { return this.title; }
    public func describe() -> string { return `${this.name()} says ${this.speak()} on ${this.legs} legs`; }
    public func legCount() -> int { return this.legs; }
}

class Dog extends Animal {
    public int tricks;
    public constructor(string title, int tricks) { super(title, 4); this.tricks = tricks; }
    public override func speak() -> string { return "woof"; }
    public func trick() -> string { return `${this.title} knows ${this.tricks} tricks`; }
}

class Puppy extends Dog {
    public constructor(string title) { super(title, 0); }
    public override func speak() -> string { return "yip, then " + super.speak(); }
}

class Bird extends Animal {
    public constructor(string title) { super(title, 2); }
}

class Plain { public int n; public func get() -> int { return this.n; } }
class Derived extends Plain { public int m; public override func get() -> int { return this.n + this.m; } }

Animal[] zoo = [new Animal("generic", 3), new Dog("Rex", 2), new Puppy("Bit"), new Bird("Tweety")];
for (var i = 0; i < zoo.len(); i++) { print(zoo[i].describe()); }

Speaker s = new Puppy("Pip");
print(s.speak());
Named nm = zoo[1];
print(nm.name());
Animal a = new Dog("Fido", 7);
print(a.legCount(), " ", a == zoo[1], " ", a != null);
Dog d = new Dog("Max", 1);
print(d.trick(), " ", d.speak());

Derived x = Derived { n: 3, m: 4 };
Plain asPlain = x;
asPlain.n = 10;
print(asPlain.get(), " ", x.get(), " ", x.n);
Plain direct = Plain { n: 1 };
print(direct.get());
print(new Puppy("Zed").legCount());
