export enum Dir { Up, Down }
export func flip(Dir d) -> Dir { if (d == Dir.Up) { return Dir.Down; } return Dir.Up; }
enum Hidden { X }
