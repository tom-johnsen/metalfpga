// More values on their way than the four there once was room for.
module t_delay_queue; reg clk; reg [7:0] n, q; always #1 clk = ~clk; always @(posedge clk) begin n = n + 1; q <= #40 n; end
initial begin clk = 0; n = 0; q = 0; #101 $display("queue n=%0d q=%0d", n, q); $finish; end endmodule
