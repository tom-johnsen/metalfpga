module sub(input go); reg [7:0] n; initial begin n = 0; begin : b #10 n = 5; #10 n = 6; end end always @(posedge go) disable b; endmodule
module t_disable2; reg a, b; sub ua(a); sub ub(b);
 initial begin a = 0; b = 0; #15 b = 1; #20 $display("n %0d %0d", ua.n, ub.n); end endmodule
