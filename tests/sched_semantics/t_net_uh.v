// modes: 4state
module t_net_uh;
  reg a, b, c;
  always @* begin a = b;
  $display("n eins %0t", $time);
  @* a = c;
  $display("n zwei %0t", $time);
  end initial begin #10 a = 0;
  #10 b = 0;
  #10 b = 1;
  #10 c = 0;
  #10 c = 1;
  #10 c = 0;
  #10 $display("n end");
  end endmodule
