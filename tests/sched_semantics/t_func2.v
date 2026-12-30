module t_func2; reg [7:0] v; integer n; function [3:0] low(input [7:0] a); begin low = 0; while (a[0] == 0 && low < 8) begin a = a >> 1; low = low + 1; end end endfunction
 initial begin v = 8'h20; $display("f a %0d", low(v)); n = low(8'h04) + low(v); $display("f b %0d", n); end endmodule
