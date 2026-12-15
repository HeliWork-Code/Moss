pick head {
  core: @print_int, @len, @grow, @shrink;
  module_types_shapes: @make_point, @make_box;
}
pick types {
  module_types_shapes: @Point as Pt, @Box;
}

struct Local {
  array int vals[1~3];
  array int open_start[2~];
  array int open_end[~2];
  array int empty[~];
  array int legacy;
}

fn int main() {
  Pt p;
  p.x = 3;
  p.y = 4;
  print_int(p.sum());
  print_int(len(p.slots));
  print_int(p.slots_len());
  grow @p.slots 2;
  print_int(len(p.slots));
  shrink @p.slots 1;
  print_int(len(p.slots));
  p.slots[0] = 9;
  print_int(p.slots[0]);

  Pt q = make_point();
  print_int(q.sum());
  q.x = 1;
  print_int(p.x);

  Box b = make_box();
  print_int(b.origin.x);
  print_int(len(b.origin.slots));
  print_int(len(b.data));

  Box c;
  print_int(c.origin.x);
  print_int(len(c.origin.slots));
  print_int(len(c.data));

  Local l;
  print_int(len(l.vals));
  grow @l.vals 2;
  print_int(len(l.vals));
  Local m;
  print_int(len(m.open_start));
  grow @m.open_start 1;
  print_int(len(m.open_start));
  print_int(len(m.open_end));
  grow @m.open_end 2;
  print_int(len(m.open_end));
  print_int(len(m.empty));
  grow @m.empty 2;
  print_int(len(m.empty));
  print_int(len(m.legacy));
  grow @m.legacy 1;
  print_int(len(m.legacy));
  return 0;
}
