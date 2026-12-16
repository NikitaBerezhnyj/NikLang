class Account {
    int balance;
    public string owner;
    protected int limit;

    public func deposit(int amount) -> int { this.balance += amount; return this.audit(); }
    func audit() -> int { return this.balance + this.limit; }
    public func copy() -> Account { return Account { balance: this.balance, owner: "copy", limit: 1 }; }
}

Account a = Account { owner: "Ann" };
print(a.owner, " ", a.deposit(5), " ", a.copy().owner);
a.owner = "Bob";
print(a.owner);
