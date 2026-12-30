module t_net_xb;
  integer s, r;
  initial begin s = 1;
  r = $random(s);
  $display("n %h %h", s, r);
  r = $random(s);
  $display("n %h %h", s, r);
  s = 2;
  r = $random(s) % 100;
  $display("n %h %0d", s, r);
  end endmodule
