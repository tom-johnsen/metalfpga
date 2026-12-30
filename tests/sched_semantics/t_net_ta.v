module t_net_ta;
  integer c;
  real r;
  initial begin c = -10;
  r = -10;
  if (r != c) $display("n differ");
  else $display("n same");
  #1 if (r != c) $display("n differ");
  else $display("n same");
  $display("n %b %b %b", r == c, c == -10.0, c < 0.5);
  r = c;
  $display("n %f", r);
  end endmodule
