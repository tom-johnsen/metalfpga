module t_net_mf;
  reg [99:0] m [0:3];
  reg [6:0] k;
  initial begin m[2] = 0;
  k = 68;
  m[2][k +: 8] <= #1 8'hab;
  m[2][3:0] <= #1 4'hc;
  m[2][99] <= #1 1;
  #2 $display("n %h", m[2]);
  end endmodule
