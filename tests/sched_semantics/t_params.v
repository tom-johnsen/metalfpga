module add #(parameter W = 4)(input [W-1:0] a, b, output [W-1:0] s, output c, output reg [W-1:0] r, output reg k, output [W-1:0] y, output [W-1:0] g);
  localparam H = W / 2;
  assign {c, s} = a + b;
  always @* {k, r} = a - b;
  assign y[W-1] = a[0]; assign y[W-2:H] = a[W-1:H+1]; assign y[0 +: H] = b[H-1:0];
  and (g[W-1], a[W-1], b[W-1]); assign g[W-2:0] = {W-1{1'b1}} & ~a;
endmodule
module two #(parameter W = 2)(input clk, input [W-1:0] d, output [W-1:0] q); wire [W-1:0] w; reg [W-1:0] hi, lo;
  genvar i; generate for (i = 0; i < W; i = i + 1) begin : g assign w[W-1-i] = d[i]; end endgenerate
  always @(posedge clk) {hi, lo} <= {w, d}; assign q = hi ^ lo;
endmodule
module t_params; reg [7:0] a, b; reg [11:0] e, f; reg clk; wire [7:0] s, r, y, g, q; wire c, k; wire [11:0] s2, r2, y2, g2; wire c2, k2;
  add #(8) u(a, b, s, c, r, k, y, g); add #(.W(12)) v(e, f, s2, c2, r2, k2, y2, g2); two #(8) t(clk, a, q);
  initial begin clk = 0; a = 8'hd7; b = 8'h95; e = 12'h123; f = 12'hfab; #1 $display("w a %h %b %h %b %h %h", s, c, r, k, y, g); $display("w b %h %b %h %b %h %h", s2, c2, r2, k2, y2, g2);
    clk = 1; #1 $display("w c %h", q); a = 8'h11; #1 $display("w d %h %b %h %b %h %h %h", s, c, r, k, y, g, q); end
endmodule
