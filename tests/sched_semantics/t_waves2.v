// modes: 4state
module t_waves2; reg [3:0] a; reg c; wire [3:0] y = a + 1; wire z; wire p; assign z = y[0] ^ c; assign p = ~z; reg [3:0] q; always @(posedge c) q <= y;
 initial begin $dumpfile("t_waves2.vcd"); $dumpvars(0, t_waves2); a = 1; c = 0; q = 0; #5 a = 2; #5 c = 1; #5 a = 7; #5 c = 0; #5 $display("w %b %b", y, q); $finish; end endmodule
