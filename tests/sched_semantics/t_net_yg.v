module t_net_yg;
  reg [19:0] a [3:0];
  reg [19:0] b;
  integer k;
  initial begin k = 12;
  a[2] = 0;
  b = 0;
  a[2][k +: 4] <= #2 4'ha;
  b[k +: 4] <= #2 4'hb;
  k = 4;
  #3 $display("n %h %h", a[2], b);
  a[2][k +: 4] <= 4'hc;
  b[k +: 4] <= 4'hd;
  a[1] = 0;
  a[1][3] <= #1 1;
  #2 $display("n %h %h %h", a[2], b, a[1]);
  end endmodule
