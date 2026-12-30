module t_net_yh;
  wire signed [3:0] v [0:1];
  wire signed [3:0] w;
  assign v[0] = -3;
  assign v[1] = 3;
  assign w = -3;
  reg signed [3:0] m [0:1];
  initial begin m[0] = -3;
  #1 $display("n %0d %0d %0d", v[0], w, m[0]);
  if (v[0] < 0) $display("n neg");
  $display("n %0d", v[0] + 0);
  end endmodule
