module t_net_md;
  reg [7:0] m [0:3];
  real r [0:2];
  integer i;
  initial begin for (i = 0;
  i < 3;
  i = i + 1) r[i] <= #1 i * 1.5;
  m[1] = 8'hff;
  m[1][5:2] <= #1 4'b0;
  #2 $display("n %b %f %f", m[1], r[1], r[2]);
  end endmodule
