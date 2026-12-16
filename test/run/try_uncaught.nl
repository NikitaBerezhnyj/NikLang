func log(string s) { print(s); }
try { throw "a"; } finally { log("cleanup"); }
print("unreachable");
