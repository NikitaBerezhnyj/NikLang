int big = 9223372036854775807;
int small = -big - 1;

func attempt(string what) -> void {
    try {
        if (what == "add") { print(big + 1); }
        elif (what == "sub") { print(small - 1); }
        elif (what == "mul") { print(big * 2); }
        elif (what == "neg") { print(-small); }
        elif (what == "div") { print(small / -1); }
        elif (what == "rem") { print(small % -1); }
        elif (what == "inc") { int x = big; x++; print(x); }
        elif (what == "addeq") { int x = big; x += 1; print(x); }
    } catch (string e) {
        print(what, ": ", e);
    }
}

attempt("add");
attempt("sub");
attempt("mul");
attempt("neg");
attempt("div");
attempt("rem");
attempt("inc");
attempt("addeq");
print(big - 1, " ", small + 1, " ", big / -1, " ", 3037000499 * 3037000499);
print(small, " ", -9223372036854775807);
print(7 / 2, " ", -7 / 2, " ", -7 % 3, " ", 6 * 7 - 2);
