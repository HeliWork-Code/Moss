moss 1000;

pick head {
  moss: @output as show;
}

fn int main() {
  __go (1 ~ 2) {
    show @ex;
  }
  return 0;
}
