enum E { A, B }
switch (E.A) {
  case E.A, E.B: { print(1); }
  default: { }
}
