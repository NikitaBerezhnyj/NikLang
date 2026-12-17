func f() {
    string? s = "a";
    if (s != null) {
        string? t = switch (1) { case 1: s = null, default: null };
        print(s.len());
    }
}
