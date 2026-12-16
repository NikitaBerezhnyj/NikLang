class AppError {
    public string message;
    public constructor(string message) { this.message = message; }
    public func describe() -> string { return "app: " + this.message; }
}
class IoError extends AppError {
    public int code;
    public constructor(string message, int code) { super(message); this.code = code; }
    public override func describe() -> string { return `io ${this.code}: ${this.message}`; }
}
class ParseError extends AppError {
    public constructor(string message) { super(message); }
}

func risky(int n) -> int {
    if (n == 1) { throw new IoError("disk", 5); }
    if (n == 2) { throw new ParseError("bad token"); }
    if (n == 3) { throw "plain text"; }
    if (n == 4) { var xs = [1]; return xs[9]; }
    return n;
}

for (var i = 0; i < 6; i++) {
    try {
        print("ok ", risky(i));
    } catch (IoError e) {
        print("io: ", e.describe(), " code ", e.code);
    } catch (AppError e) {
        print("app: ", e.describe());
    } catch (string e) {
        print("string: ", e);
    }
}

func outer() -> string {
    try {
        try { throw new ParseError("inner"); }
        catch (IoError e) { return "wrong"; }
        finally { print("inner finally"); }
    } catch (ParseError e) {
        return "outer caught " + e.message;
    }
    return "none";
}
print(outer());

try {
    try { throw new IoError("x", 1); } finally { print("cleanup"); }
} catch (AppError e) { print("rethrown ", e.describe()); }

func rethrow() {
    try { throw new IoError("again", 2); }
    catch (IoError e) { throw e; }
}
try { rethrow(); } catch (IoError e) { print("got ", e.code); }

AppError missing;
try { throw missing; } catch (string e) { print("null: ", e); }
throw new ParseError("fatal");
