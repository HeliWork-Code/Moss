pick head {
  moss: @output as show;
}

pick syntax {
  loops: @range_for;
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
  for i in counter.next() ~ counter.next() {
    show @i;
  }
  show @counter.value;

  for outer in 1~2 {
    for inner in 3~4 {
      show @(outer * 10 + inner);
    }
  }
  return 0;
}
