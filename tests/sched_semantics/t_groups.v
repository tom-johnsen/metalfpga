module leaf(input clk, input [7:0] d, output reg [7:0] q, output [7:0] n); assign n = q + d; always @(posedge clk) q <= n ^ 8'h5a; endmodule
module t_groups; reg clk = 0; reg [7:0] a, b, mem [0:7]; reg [2:0] i; wire [7:0] q0, q1, n0, n1; reg [7:0] c, e, unread; reg [95:0] w;
  wire [7:0] v = c + 1; always @* e = v ^ a; wire [7:0] z = e + mem[i]; always @* begin c = a; if (b[0]) c = a + b; end
  leaf u0(clk, z, q0, n0); leaf u1(clk, n0, q1, n1); wire [95:0] y = {w[47:0], w[95:48]} ^ {12{q1}}; wire any = |y; always #5 clk = ~clk;
  always @(posedge clk) begin w[i*8 +: 8] <= n1; w[95] <= q0[0]; unread <= unread + z; if (i == 2) mem[i] <= mem[i] + 1; i <= i + 1; end
  integer k; initial begin a = 1; b = 0; i = 0; w = 0; u0.q = 3; u1.q = 4; for (k = 0; k < 8; k = k + 1) mem[k] = k * 3; #1 $display("g %h %h %h %h", c, v, e, z);
    a = 7; #1 $display("g %h %h %h", v, e, z); b = 3; #1 $display("g %h %h %h", v, e, z); mem[i] = 200; #0 $display("g %h", z);
    repeat (6) begin @(negedge clk); $display("g %0t %h %h %h %h %b %h", $time, q0, q1, n0, y, any, mem[2]); b = b + 5; end $finish; end
endmodule
