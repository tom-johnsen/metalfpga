module t_net_uc;
  reg [3:0] c, b;
  integer n, p, q;
  always @(posedge c & b) n = n + 1;
  always @(posedge c) p = p + 1;
  always @(posedge c[1]) q = q + 1;
  initial begin n = 0;
  p = 0;
  q = 0;
  b = 15;
  for (c = 0;
  c < 11;
  c = c + 1) #10;
  b = 14;
  #1 b = 15;
  #1 b = 0;
  #1 $display("n %0d %0d %0d", n, p, q);
  end endmodule
