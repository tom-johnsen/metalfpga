// modes: 4state
module look(input [3:0] s, input c, r); always @(s) $display("s any %0d at %0t", s, $time); always @(posedge c) $display("s up %0t", $time); always @(negedge r) $display("s down %0t", $time); endmodule
module t_start; reg [3:0] s; reg c, r; look u(s, c, r); initial begin s = 3; c = 1; r = 0; #10 s = 2; c = 0; r = 1; #10 c = 1; r = 0; #10 s = 2; end endmodule
