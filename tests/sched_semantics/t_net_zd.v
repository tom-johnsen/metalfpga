module t_net_zd;
  function integer f(input integer n);
  integer i;
  begin f = 0;
  for (i = 0;
  i < n;
  i = i + 1) f = f + i * i;
  end endfunction localparam P = f(10);
  reg [P-1:0] w;
  initial begin $display("n %0d %0d", P, $bits(w));
  end endmodule
