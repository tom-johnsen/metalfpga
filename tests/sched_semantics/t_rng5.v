module sub5(input [0:3] i, output [7:4] o); assign o = {i[3], i[2], i[1], i[0]}; endmodule
module t_rng5; reg [3:0] x; wire [3:0] y; wire [0:3] z; sub5 u(x, y); assign z[0] = x[0]; assign z[1:3] = x[3:1]; initial begin x = 4'b0011; #1 $display("r a %b %b", y, z); end endmodule
