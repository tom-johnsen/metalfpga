// modes: 4state
module t_net_pr1;
  parameter [1:4] p = 4'b1100;
  parameter [7:0] f = 8'hf1;
  integer i;
  initial begin for (i = 0;
  i < 6;
  i = i + 1) $write("%b%b ", p[i], f[i]);
  $display("%b %b", p[2:3], f[i -: 2]);
  end endmodule
