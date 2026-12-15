pick head {
  core: @print_int;
  module_types_pa: @make as make_a;
  module_types_pb: @make as make_b;
}
pick types {
  module_types_pa: @Point as A;
  module_types_pb: @Point as B;
}

fn int main() {
  A a = make_a();
  B b = make_b();
  print_int(a.value());
  print_int(b.value());
  print_int(a.x);
  print_int(b.y);
  return 0;
}
