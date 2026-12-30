// Delays in the module's unit, rounded to its precision; times as they are.
`timescale 10ns/1ns
module slow(input a, output y); assign #2.5 y = a; initial #3 $display("time slow %0t %0d", $time, $time); endmodule
`timescale 1ns/100ps
module t_timescale;
  reg a; wire y, z; real r;
  slow u(a, y); buf #1.26 g(z, a);
  initial begin
    a = 0; #2.5 $display("time a %0t %0d %0f", $time, $time, $realtime);
    #0.04 $display("time b %0t %0f", $time, $realtime); #0.06 $display("time c %0t %0f", $time, $realtime);
    #50 a = 1; #1.2 $display("time z %b", z); #0.2 $display("time z %b", z); #23 $display("time y %b", y); #1 $display("time y %b", y);
    r = 1.5; #r $display("time d %0t %0f", $realtime, $realtime); #(r*2) $display("time e %0f", $realtime); a = #1.75 0; $display("time f %0f", $realtime);
    $timeformat(-9, 2, " ns", 10); $display("time g %t", $realtime);
    $finish;
  end
endmodule
