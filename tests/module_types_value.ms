pick head {
  core: @print_int;
  module_types_shapes: @make_point;
}

fn int main() {
  print_int(make_point().sum());
  print_int(make_point().x);
  return 0;
}
