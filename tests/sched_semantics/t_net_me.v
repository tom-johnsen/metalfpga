module t_net_me;
  reg [11:4] m [2:5];
  reg [2:0] i;
  reg [3:0] k;
  initial begin m[3] = 0;
  i = 3;
  k = 9;
  m[i][k] <= #1 1;
  m[i][k -: 3] <= #2 3'b101;
  #1.5 $display("n %b", m[3]);
  #1 $display("n %b", m[3]);
  end endmodule
