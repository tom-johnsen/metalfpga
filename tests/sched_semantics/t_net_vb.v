module t_net_vb;
  reg a, c, d;
  initial begin #1;
  forever begin @* a = c & d;
  $display("n t %0t %b", $time, a);
  end end initial begin c = 0;
  d = 1;
  #5 c = 1;
  #5 d = 0;
  #5 $display("n end");
  end endmodule
