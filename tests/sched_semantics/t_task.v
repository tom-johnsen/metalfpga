module t_task; integer g; reg [7:0] q; task add(input [7:0] a, input [7:0] b, output [8:0] s); begin #2 s = a + b; g = g + 1; end endtask
 task automatic rec(input integer n); if (n > 0) begin $display("t r %0d", n); rec(n - 1); end endtask
 reg [8:0] s; initial begin g = 0; add(200, 100, s); $display("t a %0d %0d %0d", s, g, $time); add(1, 2, s); $display("t b %0d %0d", s, g); rec(3); end endmodule
