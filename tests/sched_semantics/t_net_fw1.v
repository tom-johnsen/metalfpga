module t_net_fw1;
  reg a;
  wire b, c, d;
  wire [3:0] v, u;
  assign b = a;
  assign c = ~b;
  and (d, b, 1'b1);
  assign v = {4{a}};
  assign u = v + 1;
  initial begin a = 0;
  #1 $display("n %b %b %b %h", b, c, d, u);
  force b = 1;
  force v = 4'h7;
  #1 $display("n %b %b %b %h", b, c, d, u);
  a = 1;
  #1 release b;
  release v;
  #1 $display("n %b %b %b %h", b, c, d, u);
  end endmodule
