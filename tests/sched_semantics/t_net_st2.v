// modes: 4state
module t_net_st2;
  reg a, b;
  wand w;
  wor o;
  triand t;
  assign w = a;
  assign w = b;
  assign o = a;
  assign o = b;
  assign t = a;
  assign t = b;
  initial begin a = 0;
  b = 1;
  #1 $display("n %b %b %b", w, o, t);
  a = 1'bz;
  #1 $display("n %b %b %b", w, o, t);
  a = 1'bx;
  #1 $display("n %b %b %b", w, o, t);
  a = 1;
  #1 $display("n %b %b %b", w, o, t);
  end endmodule
