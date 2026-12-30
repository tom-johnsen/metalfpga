module cnt; integer n; initial n = 0; task inc(input integer d); begin n = n + d; help; end endtask task help; n = n + 100; endtask
 function [7:0] twice(input [7:0] a); twice = a * 2; endfunction endmodule
module t_xtask; cnt u(); cnt v(); event e; reg c; integer k; reg [7:0] b;
 always @(posedge c or e) k = k + 1;
 initial begin c = 0; k = 0; #1; u.inc(3); v.inc(4); u.inc(5); $display("x a %0d %0d", u.n, v.n); #1 -> e; #1 c = 1; #1 c = 0; #1 -> e; #1 $display("x b %0d", k); b = u.twice(21); $display("x c %0d", b); end endmodule
