class Account {
    string owner;
    int[] history;
    int balance;

    public constructor(string owner, int start) {
        if (start < 0) { throw "negative start"; }
        this.owner = owner;
        this.balance = start;
        this.history.push(start);
    }

    public func deposit(int amount) { this.balance += amount; this.history.push(amount); }
    public func report() -> string { return `${this.owner}: ${this.balance} after ${this.history.len()} moves`; }
    public func clone() -> Account { return new Account(this.owner + "'", this.balance); }
}

class Counter {
    int n;
    public constructor() { this.n = 10; }
    public func next() -> int { this.n++; return this.n; }
}

var a = new Account("Ann", 5);
a.deposit(7);
print(a.report());
print(a.clone().report());
var c = new Counter();
print(c.next(), " ", c.next());
Account[] all = [a, new Account("Bob", 1)];
print(all[1].report(), " ", all.len());

try { var bad = new Account("Eve", -1); print("unreachable"); } catch (string e) { print("caught ", e); }
func make(string who) -> Account { return new Account(who, 0); }
print(make("Zed").report());
