module t_strobe2; reg [3:0] a, b; reg clk; integer i;
  always @(posedge clk) begin b <= a; $strobe("s one %0d %0d", a, b); end
  initial begin clk = 0; a = 3; b = 0; #1 clk = 1; a = 4; #1 clk = 0; $strobe("s two %0d %0d", a, b); for (i = 0; i < 2; i = i + 1) begin a = a + 1; #1 clk = 1; #1 clk = 0; end $strobe("s end %m %0t", $time); end
endmodule
