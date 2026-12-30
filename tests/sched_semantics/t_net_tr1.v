// modes: 4state
module t_net_tr1;
  reg a, e;
  wire x, y, z;
  assign x = a;
  tran (x, y);
  tranif1 (y, z, e);
  initial begin a = 1;
  e = 0;
  #1 $display("n %b %b %b", x, y, z);
  e = 1;
  #1 $display("n %b %b %b", x, y, z);
  a = 0;
  #1 $display("n %b %b %b", x, y, z);
  end endmodule
