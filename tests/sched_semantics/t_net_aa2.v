// modes: 4state
module t_net_aa2; wire [4:1] a = 4'h8; wire [0:0] s0 = 0; wire [2:0] s2 = 3; initial begin #1 $display("n %b %b", a[s0], a[s2 + 1]); if (a[s0] === 1'bx) $display("n x"); end endmodule
