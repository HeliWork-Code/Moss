moss 1000;

pick head {
  moss: @output as show;
}

pick syntax {
  loops: @go;
}

fn int main() {
  __go (1 ~ 2) {
    __go (3 ~ 4) {
      show @ex;
    }
    show @ex;
  }
  return 0;
}
