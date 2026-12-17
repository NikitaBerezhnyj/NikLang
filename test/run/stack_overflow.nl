func down(int n) -> int {
    return down(n + 1) + 1;
}

func attempt() -> void {
    try {
        print(down(0));
    } catch (string e) {
        print("caught: ", e);
    }
}

attempt();
attempt();

func sum(int n) -> int {
    if (n == 0) { return 0; }
    return n + sum(n - 1);
}
print(sum(10000));
