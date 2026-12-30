module inner; reg [3:0] n; task put(input [3:0] v); begin n = v; end endtask endmodule
module t_gentask; parameter P = 2; genvar i;
  generate if (P == 2) begin : two reg [7:0] k; task show(input [7:0] a); begin k = a; $display("g show %0d %0d", a, k); end endtask end endgenerate
  generate for (i = 0; i < 2; i = i + 1) begin : row inner u(); end endgenerate
  initial begin two.show(5); row[0].u.put(3); row[1].u.put(4); #1 $display("g rows %0d %0d %0d", row[0].u.n, row[1].u.n, two.k); end
endmodule
