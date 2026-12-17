export struct Point { public float x; public float y; public func len() -> float { return x; } }
struct Tagged implements Named { public string label; public constructor(string l) { this.label = l; } }
