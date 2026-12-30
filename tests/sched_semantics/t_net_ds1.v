// modes: 4state
module t_net_ds1;
  reg p, e, f;
  wire (weak0, weak1) v = p;
  buf (highz0, strong1) d0 (v, e);
  not (strong0, highz1) d1 (v, f);
  initial begin p = 0;
  e = 0;
  f = 0;
  #1 $display("n %b", v);
  e = 1;
  #1 $display("n %b", v);
  e = 0;
  p = 1;
  f = 1;
  #1 $display("n %b", v);
  e = 1;
  #1 $display("n %b", v);
  end endmodule
