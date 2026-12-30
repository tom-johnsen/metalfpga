// modes: 4state
module t_net_vc;
  reg a, b, c;
  always @(b) begin a = b;
  $display("n eins %0t", $time);
  @(c) a = c;
  $display("n zwei %0t", $time);
  end initial begin #10 b = 0;
  #10 c = 0;
  #10 b = 1;
  #10 c = 1;
  #10 $display("n end");
  end endmodule
