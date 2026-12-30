// icarus: -gspecify
// modes: 4state
module dly(input a, b, c, output y, q); wire w; and (w, a, b); assign y = w; reg r; always @(posedge c) r = a; assign q = r;
 specify specparam tr = 3, tf = 5; (a => y) = (tr, tf); (b => y) = 2; (posedge c => (q +: a)) = (4, 6); endspecify endmodule
module t_paths; reg a, b, c; wire y, q; dly u(a, b, c, y, q); initial begin $monitor("p %0t %b %b", $time, y, q); a = 0; b = 1; c = 0; #10 a = 1; #10 a = 0; #10 a = 1; #10 b = 0; #10 c = 1; #10 c = 0; a = 0; #10 c = 1; #20 $finish; end endmodule
