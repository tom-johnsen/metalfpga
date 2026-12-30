module t_rng3; reg [3:-4] b; initial begin b = 8'hc3; $display("r a %b %b %b", b[-4], b[3], b[3:0]); b[-1:-4] = 4'hf; $display("r b %b", b); end endmodule
