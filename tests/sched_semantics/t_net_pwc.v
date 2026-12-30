module t_net_pwc;
  reg [70:0] u, v;
  reg c;
  initial begin u = 3;
  v = 7;
  c = 0;
  $display("n %0d", c ? v : u * v);
  $display("n %0d", (u == 5) ? v : u * v);
  $display("n %0d", c ? 71'd1 : u * v);
  end endmodule
