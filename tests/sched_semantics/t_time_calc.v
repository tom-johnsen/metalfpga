// $time in calculations, waited for and stored.
module t_time_calc;
  reg [63:0] q; time t;
  initial #3 $display("calc %0d %0d", $time + 1, $time);
  initial begin #30 q = $time + 7; t = $time; $display("calc %0d %0d %0d", q, t, ($time + 64'd50) / 64'd10); $display("calc %0f %0d", $realtime * 0.5, $stime / 10); #10 $finish; end
  initial begin #20; #5 if ($time > 24) $display("calc late"); end
endmodule
