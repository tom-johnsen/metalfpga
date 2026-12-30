module t_net_ue;
  integer n;
  reg [31:0] a, b, c;
  reg [8*8:1] s;
  initial begin n = $sscanf("123 hex beaf bin 0101", "%d hex %h bin %b", a, b, c);
  $display("n %0d %0d %h %b", n, a, b, c);
  n = $sscanf("x=12,y=-5 abc", "x=%d,y=%d %s", a, b, s);
  $display("n %0d %0d %0d %0s", n, a, $signed(b), s);
  n = $sscanf("7 q", "%d %d", a, b);
  $display("n %0d %0d", n, a);
  end endmodule
