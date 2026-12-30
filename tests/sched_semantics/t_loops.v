module t_loops; integer i, j, n; initial begin : blk n = 0; for (i = 0; i < 5; i = i + 1) begin : inner if (i == 3) disable blk2; for (j = i; j < 5; j = j + 1) n = n + j; end end
 initial begin : blk2 end
 integer k; initial begin #1; k = 0; begin : out forever begin k = k + 1; if (k > 7) disable out; #1; end end $display("l a %0d %0d", k, n); k = 10; while (k > 3) k = k - 2; $display("l b %0d", k); repeat (k) k = k + 1; $display("l c %0d", k); end endmodule
