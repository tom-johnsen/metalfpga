module t_net_mh;
  integer i;
  reg [31:0] r;
  reg ok;
  initial begin $display("n %h", $random);
  ok = 1;
  for (i = 0;
  i < 200;
  i = i + 1) begin r = {$random} % 10;
  if (r > 9) ok = 0;
  end $display("n %b %h", ok, $random);
  $display("n %0d", $random % 100);
  if ($random > 0) $display("n pos");
  else $display("n neg");
  end endmodule
