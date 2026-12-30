module t_net_ya5;
  reg [99:0] r;
  reg signed [99:0] s;
  integer i;
  initial begin r = 277555756156289135105;
  $display("n %0d", r);
  s = 100'sd1208925819614629174706175;
  $display("n %0d %b", s, s > -1);
  s = -80'sd604462909807314587353087;
  $display("n %0d", s);
  if (s < 0) $display("n neg");
  r = 'd18446744073709551616;
  $display("n %h", r);
  i = 'd4294967295;
  $display("n %0d", i);
  r = 66'd3;
  $display("n %h", r);
  end endmodule
