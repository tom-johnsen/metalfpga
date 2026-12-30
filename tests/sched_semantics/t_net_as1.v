module t_net_as1;
  integer s;
  reg d;
  initial begin assign d = s;
  s = 1;
  #1 $display("n %b", d);
  s = 0;
  #1 $display("n %b", d);
  end endmodule
