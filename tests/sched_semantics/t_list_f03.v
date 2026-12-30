module t_list_f03;
  reg [3:0] i, j;
  reg [7:0] v;
  integer n;
  initial begin n = 0;
  for (i = 0;
  i < 3;
  i = i + 1) for (j = 13;
  j != 0;
  j = j + 1) begin v = {i, j};
  n = n + v;
  if (~i > 12) n = n + 1;
  end $display("n %0d %0d %0d", n, i, j);
  end endmodule
