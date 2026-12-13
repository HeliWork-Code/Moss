pick head {
  moss: @output as show;
}

pick syntax {
  loops: @range_for;
}

fn int main() {
  int total = 0;
  for i in 1~2 total = total + i;
  show @total;

  array int values[2] = {3, 4};
  for value in values {
    show @value;
  }

  for (int index = 5; index < 7; index = index + 1) {
    show @index;
  }
  return 0;
}
