module t_sar;
  reg signed [7:0] x; reg signed [15:0] y; reg [7:0] u; reg signed [31:0] z; reg [7:0] i, k; reg signed [39:0] q;
  initial begin
    x = -8'sd100; y = -16'sd1000; u = 8'h9c; z = -5; q = -40'sd3000000000; k = 2;
    #1 $display("sar x=%0d y=%0d", x >>> 1, y >>> 3);
    y = x >>> 2; $display("sar y=%0d", y);
    y = $signed({u, 8'h00}) >>> 8; $display("sar cat=%0d", y);
    y = $signed({x, 8'h00}) >>> k; $display("sar cat k=%0d", y);
    z = z >>> 1; $display("sar z=%0d q=%0d", z, q >>> 4);
    $display("sar div %0d %0d %0d", x / 8'sd3, x % 8'sd7, y / x);
    $display("sar cmp %b %b %b", x < 8'sd0, x < y, x > u);
    $display("sar uns %h", u >>> 2);
  end
endmodule
