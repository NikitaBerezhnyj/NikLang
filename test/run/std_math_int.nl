import { absInt, minInt, maxInt, sign, powInt } from "std/math";

print(absInt(-7), " ", minInt(4, -2), " ", maxInt(4, -2), " ", sign(-9), sign(0), sign(5));
print(powInt(2, 10), " ", powInt(-3, 3), " ", powInt(5, 0));
try { powInt(2, 70); } catch (string e) { print(e); }
try { powInt(2, -1); } catch (string e) { print(e); }
