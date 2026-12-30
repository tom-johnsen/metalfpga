// modes: 4state
module t_net_st3;
  reg a, e;
  wire p, q;
  pullup (p);
  pulldown (q);
  assign p = e ? a : 1'bz;
  bufif1 (q, a, e);
  initial begin a = 0;
  e = 0;
  #1 $display("n %b %b", p, q);
  e = 1;
  #1 $display("n %b %b", p, q);
  a = 1;
  #1 $display("n %b %b", p, q);
  end endmodule
