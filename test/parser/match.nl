enum E { A, B }
match (E.A) {
  E.A, E.B => { print(1); }
  else => { }
}
