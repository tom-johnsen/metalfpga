// Delays in parentheses inside processes.
module t_paren_delay;
  parameter PERIOD = 10; reg clk; reg [3:0] n, q;
  always #(PERIOD/2) clk = ~clk;
  always @(posedge clk) begin n = n + 1; q <= #(PERIOD/5) n; end
  initial begin clk = 0; n = 0; q = 0; #(PERIOD*3 + 1) $display("paren %0t n=%0d q=%0d", $time, n, q); #(1:2:3) $display("paren %0t n=%0d q=%0d", $time, n, q); q = #(4) n + 4'd1; $display("paren %0t q=%0d", $time, q); $finish; end
endmodule
