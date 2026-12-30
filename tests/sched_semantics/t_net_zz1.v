module t_net_zz1;
  reg [63:0] a, b, c;
  reg signed [11:0] k;
  initial begin a = $unsigned(((193 * 12'shd9e) <<< 12));
  $display("n %h", a);
  b = $unsigned(193 * 12'shd9e);
  $display("n %h", b);
  k = 12'shd9e;
  c = $unsigned((193 * k) <<< 12);
  $display("n %h", c);
  a = $unsigned(-5);
  $display("n %h", a);
  a = $unsigned(3 - 5);
  $display("n %h", a);
  end endmodule
