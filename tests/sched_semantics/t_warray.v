// modes: 4state
module leaf #(parameter N = 1)(input [3:0] a, output [3:0] y); assign y = a + N; endmodule
module t_warray; reg [3:0] a, b; reg [1:0] i; wire [3:0] w [0:3]; wire [0:3] v [5:2]; wire [3:0] m [0:1][0:1]; wire [3:0] c [0:3]; wire [7:0] f;
  assign w[0] = a; assign w[1] = ~a, w[2][3:2] = a[1:0]; assign v[2] = a; assign v[5][0:1] = b[1:0]; assign m[1][0] = a ^ b; assign m[0][1] = w[1];
  genvar g; generate for (g = 0; g < 3; g = g + 1) begin : gen leaf #(g + 1) l(c[g], c[g + 1]); end endgenerate assign c[0] = b;
  wire [3:0] two, one; leaf #(.N(3)) x(.a(w[1]), .y({w[3]})); assign f = {w[0], w[3]};
  initial begin a = 5; b = 9; #1 for (i = 0; i < 3; i = i + 1) $display("w a%0d %b %h", i, w[i], c[i]); $display("w b %b %b %b %h %h %h", w[3], v[2], v[5], m[1][0], m[0][1], c[3]); a = 8; b = 2; #1 $display("w c %b %b %b %h %h %h %h", w[3], v[2], v[5], m[1][0], m[0][1], c[3], f); i = 1; $display("w d %h %h %h", m[i][0], m[0][i], c[i+2]); end endmodule
