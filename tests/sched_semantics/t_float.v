// modes: 4state
module part(output [7:0] y, input a); assign y[3] = a; assign y[5:4] = {2{~a}}; endmodule
module t_float; reg a; wire [7:0] y; wire [99:0] w; tri1 [3:0] p; part u(y, a); assign w[70] = a; assign p[0] = a; wire [3:0] n; assign n = a;
 initial begin a = 1; #1 $display("z a %b %b %b", y, p, n); $display("z b %b", w); a = 0; #1 $display("z c %b %b", y, p); end endmodule
