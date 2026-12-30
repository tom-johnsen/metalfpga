module cnt #(parameter N = 3, parameter DEPTH = 1)(input [N-1:0] a, output [N+DEPTH-1:0] y);
  generate if (DEPTH > 1) begin : more wire [N+DEPTH-2:0] t; cnt #(N, DEPTH - 1) inner(a, t); assign y = {t[0], t}; end else begin : last assign y = {^a, a}; end endgenerate
endmodule
module t_gen2; reg [3:0] a; wire [6:0] y; cnt #(4, 3) c(a, y); wire [3:0] g; genvar i;
  generate for (i = -2; i < 2; i = i + 1) begin : b assign g[i + 2] = a[1 - i]; initial #(i + 5) $display("g b %0d %b %s", i, i < 0, "text"); end endgenerate
  function [7:0] pick(input [1:0] s); case (s) 0: pick = "a"; 1: pick = "b"; default: pick = "c"; endcase endfunction
  initial begin a = 4'b0111; #1 $display("g a %b %b %s", y, g, pick(a[1:0])); a = 4'b1000; #1 $display("g c %b %b %s", y, g, pick(a[1:0])); end endmodule
