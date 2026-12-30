module t_net_tb;
  real r [0:2];
  integer i;
  initial begin i = 1;
  r[1] = 2.5;
  r[i + 1] = -1;
  $display("n %f %f %0d", r[1], r[2], r[1]);
  #1 $display("n %f", r[i]);
  end endmodule
