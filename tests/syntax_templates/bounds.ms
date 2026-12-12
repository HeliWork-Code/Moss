moss 1000;

pick head {
  moss: @output as show;
}

pick syntax {
  loops: @go;
}

struct Counter {
  int value;
  fn int next() {
    value = value + 1;
    return value;
  }
}

fn int main() {
  Counter counter;
  __go (counter.next() ~ counter.next()) {
    show @ex;
  }
  show @counter.value;
  return 0;
}
