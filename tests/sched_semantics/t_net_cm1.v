// modes: 4state
module t_net_cm1;
  reg d, n, p;
  wire o, o2;
  cmos (o, d, n, p);
  rcmos (o2, d, n, p);
  initial begin d = 1;
  n = 1;
  p = 1;
  #1 $display("n %b %b", o, o2);
  n = 0;
  #1 $display("n %b", o);
  p = 0;
  #1 $display("n %b", o);
  d = 0;
  #1 $display("n %b", o);
  end endmodule
