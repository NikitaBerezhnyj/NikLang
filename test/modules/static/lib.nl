export class Ids {
    public static int next = 100;
    public static func take() -> int { Ids.next += 1; return Ids.next; }
}
