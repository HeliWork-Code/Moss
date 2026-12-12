// `moss` has no capability named @nope -- picking it must fail.

pick head {
  moss: @nope as show;
}

fn int main() {
  return 0;
}
