enum Color { Red, Green, Blue }
enum Level { Low, High, }

class Light {
    public Color color;
    public constructor(Color color) { this.color = color; }
    public func next() -> Color {
        if (this.color == Color.Red) { return Color.Green; }
        if (this.color == Color.Green) { return Color.Blue; }
        return Color.Red;
    }
}

Color c = Color.Green;
print(c, " ", Color.Blue, " ", c == Color.Green, " ", c != Color.Red);
print(`${c} then ${Level.High}`);
Color zero;
print(zero);
Light l = new Light(Color.Blue);
print(l.color, " ", l.next(), " ", new Light(Color.Red).next());
func pick(bool warm) -> Color { if (warm) { return Color.Red; } return Color.Blue; }
print(pick(true), " ", pick(false));
Color[] all = [Color.Red, Color.Blue];
all.push(Color.Green);
print(all.len(), " ", all[2], " ", all[0] == Color.Red);
const Color FAV = Color.Green;
var inferred = Color.Blue;
print(FAV, " ", inferred, " ", toString(inferred) + "!");
