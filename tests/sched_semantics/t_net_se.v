// modes: 4state
module t_net_se;
  integer n;
  reg [31:0] a;
  reg [7:0] b;
  initial begin n = $sscanf("01xz zx1", "%b %b", a, b);
  $display("n %0d %b %b", n, a[3:0], b);
  n = $sscanf("1x", "%h", a);
  $display("n %0d %h", n, a);
  n = $sscanf("3z", "%o", a);
  $display("n %0d %o", n, a[5:0]);
  end endmodule
