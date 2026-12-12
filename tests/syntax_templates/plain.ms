moss 1000;

pick head {
  moss: @output as show;
}

pick syntax {
  loops: @go;
}

fn int main() {
  __go (2 ~ 4) {
    show @ex;
  }
  return 0;
}
