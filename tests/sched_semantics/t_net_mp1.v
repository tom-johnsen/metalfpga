// modes: 4state
module t_net_mp1;
  reg [3:0] a, b;
  reg e;
  wire [7:0] w;
  assign w[3:0] = a;
  assign w[5:2] = e ? b : 4'bz;
  assign w = 8'b1zzz_zzzz;
  initial begin a = 5;
  b = 4'b1001;
  e = 0;
  #1 $display("n %b", w);
  e = 1;
  #1 $display("n %b", w);
  end endmodule
