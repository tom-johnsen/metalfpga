module t_net_xg;
  reg [19:0] a [15:0];
  reg [3:0] idx [3:1];
  initial begin idx[1] = 2;
  idx[2] = 3;
  idx[3] = 4;
  a[2] = 0;
  a[idx[1]][idx[2]*4 +: 4] <= #(idx[3]) 4'ha;
  #4 $display("n %h", a[2]);
  #1 $display("n %h", a[2]);
  end endmodule
