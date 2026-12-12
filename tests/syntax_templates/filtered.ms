moss 1000;

pick head {
  moss: @output as show;
}

pick syntax {
  loops: @go;
}

fn int main() {
  __go (1 ~ 5) when (ex % 2 == 0) {
    show @ex;
  }
  return 0;
}
