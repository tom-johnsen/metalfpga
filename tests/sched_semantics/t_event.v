// modes: 4state
module t_event; event e; reg c; integer n; always @(e) n = n + 1; always @(posedge c or negedge c) n = n + 10; initial begin n = 0; c = 0; #1 -> e; #1 -> e; c = 1; #1 c = 0; #1 $display("e a %0d", n); wait (n > 5) $display("e b"); c = 1; @(negedge c or e) $display("e never"); end initial #20 -> e; endmodule
