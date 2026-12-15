pick head {
  core: @print_int, @len, @grow;
  module_types_box: @make_box, @echo;
}
pick types {
  module_types_box: @Box as BoxT;
  module_types_shapes: @Point as Pt;
}

fn int main() {
  BoxT b = make_box();
  print_int(b.get());
  print_int(b.p.x);
  print_int(len(b.data));
  grow @b.data 1;
  print_int(len(b.data));
  Pt p;
  p.x = 7;
  print_int(p.sum());
  Pt q = echo(p);
  print_int(q.x);
  return 0;
}
