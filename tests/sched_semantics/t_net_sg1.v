module t_net_sg1;
  integer v;
  reg signed [31:0] a, b;
  initial begin v = 32'h80000000;
  $display("n %0d %0d", (180 * v) ? 1 : 2, (v + v) ? 1 : 2);
  a = 32'h7fffffff;
  if (a + 1 > a) $display("n wrong");
  else $display("n right");
  if (-v < 0) $display("n neg");
  b = a * a;
  $display("n %0d %0d", b, (a * 2) / 2);
  $display("n %h %h", (+12'shc16) >>> 15, 12'shc16 >>> 3);
  end endmodule
