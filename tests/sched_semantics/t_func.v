module t_func; function [7:0] f(input [7:0] a, input [7:0] b); f = a > b ? a - b : b - a; endfunction
 function integer fact(input integer n); integer i; begin fact = 1; for (i = 2; i <= n; i = i + 1) fact = fact * i; end endfunction
 function automatic integer fib(input integer n); fib = n < 2 ? n : fib(n-1) + fib(n-2); endfunction
 function [3:0] cnt; input [7:0] v; integer k; begin cnt = 0; for (k = 0; k < 8; k = k + 1) if (v[k]) cnt = cnt + 1; end endfunction
 reg [7:0] x; initial begin x = 8'd200; $display("f a %0d %0d", f(x, 8'd50), f(8'd3, x)); $display("f b %0d", fact(5)); $display("f c %0d", cnt(x)); $display("f d %0d", fib(10)); end endmodule
