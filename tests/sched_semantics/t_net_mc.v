module t_net_mc;
  reg [7:0] m [0:3];
  integer i;
  initial begin for (i = 0;
  i < 4;
  i = i + 1) m[i] = 0;
  for (i = 0;
  i < 4;
  i = i + 1) m[i][i +: 3] <= #1 3'b101;
  for (i = 0;
  i < 4;
  i = i + 1) m[i][7] <= #1 i;
  #2 for (i = 0;
  i < 4;
  i = i + 1) $display("n %b", m[i]);
  end endmodule
