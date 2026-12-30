module t_net_ya1;
  reg [199:0] r;
  initial begin r = 200'd277555756156289135105907917022705078125;
  $display("n %0d", r);
  r = 5;
  r = r ** 55;
  $display("n %h", r);
  if (r == 200'd277555756156289135105907917022705078125) $display("n eq");
  if (r != 200'd277555756156289135105907917022705078125) $display("n ne");
  r = 80'd1208925819614629174706175;
  $display("n %h", r);
  end endmodule
