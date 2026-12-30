module t_net_tc;
  integer c;
  real r;
  initial begin c = -3;
  for (r = -3;
  r <= 3;
  r = r + 2) begin #1 if (r != c) $display("n differ %f %0d", r, c);
  c = c + 2;
  end $display("n end %f", r);
  end endmodule
