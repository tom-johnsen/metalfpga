module h2; reg [7:0] v; initial v = 3; task inc; v = v + 1; endtask endmodule
module t_hier; h2 u(); initial begin #1 $display("h a %0d", u.v); u.v = 9; $display("h b %0d", u.v); u.inc; $display("h c %0d", u.v); end endmodule
