module sp #(parameter NAME = "none", parameter [3:0] K = 20, parameter signed [7:0] S = 200)(output [7:0] y); assign y = NAME == "adder" ? 1 : 2;
  initial begin #2 $display("p %s %0d %0d %0d %h", NAME, K, S, y, {K, 4'h1}); end
  generate if (NAME == "a long name here") begin initial #3 $display("p long"); end else begin initial #3 $display("p other %0d", K); end endgenerate endmodule
module t_strpar; localparam T = "hey"; localparam integer I = -3; localparam [70:0] BIG = 71'h12_3456789A_BCDEF012; wire [7:0] a, b, c; sp u(a); sp #("adder", 7, -1) v(b); sp #(.NAME("a long name here")) w(c);
  reg [8*20:1] s; initial begin s = T; $display("p a %0s %0d %h", s, I, BIG); end endmodule
