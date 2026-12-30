// modes: 4state
module t_net_tr3;
  reg a, b, e, f;
  wire p, q, r, s;
  assign p = a;
  bufif1 (s, b, f);
  tranif1 (p, q, e);
  tran (q, r);
  tranif0 (r, s, e);
  pullup (r);
  initial begin e = 0;
  f = 0;
  a = 0;
  b = 0;
  #1 $display("n %b %b %b %b", p, q, r, s);
  e = 1;
  #1 $display("n %b %b %b %b", p, q, r, s);
  f = 1;
  e = 0;
  #1 $display("n %b %b %b %b", p, q, r, s);
  a = 1;
  e = 1;
  #1 $display("n %b %b %b %b", p, q, r, s);
  end endmodule
