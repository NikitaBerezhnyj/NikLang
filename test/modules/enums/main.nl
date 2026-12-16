import { Dir, flip } from "./dir.nl";
Dir d = Dir.Up;
print(d, " ", flip(d), " ", flip(flip(d)) == d);
enum Dir2 { Up }
print(Dir2.Up);
