// modes: 4state
module t_net_tr2;
  reg a, b;
  wire x, y;
  assign (weak1, weak0) x = a;
  assign y = b;
  tran (x, y);
  initial begin a = 1;
  b = 0;
  #1 $display("n %b %b", x, y);
  b = 1'bz;
  #1 $display("n %b %b", x, y);
  b = 1;
  a = 0;
  #1 $display("n %b %b", x, y);
  end endmodule
