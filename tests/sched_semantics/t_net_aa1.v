// modes: 4state
module t_net_aa1; wire [3:0] f; reg [3:0] s; wire [3:0] g = f;  initial begin #1 $display("n %b", g); force f = 5; #1 $display("n %b %b", f, g); release f; #1 $display("n %b %b", f, g); end endmodule
