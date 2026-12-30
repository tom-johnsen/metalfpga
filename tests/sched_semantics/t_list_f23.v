module t_list_f23;
  integer n;
  reg [31:0] x;
  function integer f(input integer a);
  begin f = 0;
  while (a > 0) begin f = f + a % 10;
  a = a / 10;
  end end endfunction wire [31:0] w = f(x);
  initial begin x = 98765;
  #1 $display("n %0d %0d", f(12345), w);
  x = 11;
  #1 $display("n %0d", w);
  n = f(f(999)) + f(18);
  $display("n %0d", n);
  end endmodule
