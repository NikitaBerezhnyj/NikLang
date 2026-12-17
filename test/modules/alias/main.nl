import { name as nameA, Box as Crate, LIMIT as MAX } from "./a.nl";
import { name as nameB, Color as Paint } from "./b.nl";

Crate c = Crate { v: MAX };
print(nameA(), nameB(), " ", c.v, " ", Paint.Green);
