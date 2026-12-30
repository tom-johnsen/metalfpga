module t_net_pwe;
  reg [70:0] u, v;
  reg [31:0] a;
  initial begin u = 3;
  v = 7;
  a = 5;
  $display("n %0d", (u == 5) ? a : a * a);
  $display("n %0d", (a == 4) ? v : u + v);
  $display("n %0d", (u == 5) ? v : u);
  end endmodule
