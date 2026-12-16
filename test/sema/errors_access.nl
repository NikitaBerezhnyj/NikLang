class Account {
    int balance;
    public string owner;
    protected int limit;
    func audit() -> int { return this.balance; }
    public func peek() -> int { return this.audit(); }
}
Account a = Account { owner: "Ann" };
print(a.balance);
a.balance = 1;
print(a.limit);
print(a.audit());
Account b = Account { balance: 1, limit: 2 };
print(a.peek());
