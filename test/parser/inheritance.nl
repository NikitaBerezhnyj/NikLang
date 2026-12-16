export interface Shape { func area() -> int; func name() -> string; }
class Dog extends Animal implements Speaker, Named {
    public constructor(string title) { super(title, 4); }
    public override func speak() -> string { return super.speak() + "!"; }
}
