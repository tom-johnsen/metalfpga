module t_net_pwd;
  reg [70:0] u, v, w;
  reg c;
  initial begin u = 3;
  v = 7;
  c = 0;
  w = c ? v : u * v;
  $display("n %0d", w);
  w = (u == 5) ? v : u * v;
  $display("n %0d", w);
  c = 1;
  w = c ? u * v : v;
  $display("n %0d", w);
  w = (u == 3) ? (v == 7) ? u * v : u : v;
  $display("n %0d", w);
  end endmodule
