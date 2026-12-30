// Between real and integer: rounding, signs, widths.
module t_real_convert;
  real r, q; integer i; reg [7:0] u; reg signed [7:0] s; reg [63:0] w; reg signed [39:0] m; reg [3:0] n;
  wire [7:0] cont; assign cont = r * 2; wire real_gt; assign real_gt = r > s;
  initial begin
    i = 2.5; $display("conv half %0d", i); i = -2.5; $display("conv half %0d", i); i = 0.49999999999999994; $display("conv below %0d", i);
    r = 1.5; i = r; u = r; n = r + 13.2; $display("conv var %0d %0d %0d", i, u, n); r = -r; i = r; s = r * 3; $display("conv neg %0d %0d", i, s);
    w = 1.0e12; $display("conv wide %0d", w); r = 6.0e9; w = r + 0.6; m = -r; $display("conv wide %0d %0d", w, m);
    s = -7; u = 249; r = s; q = u; $display("conv back %f %f", r, q); r = s + 0.5; q = u * 0.5; $display("conv mix %f %f", r, q);
    r = -m; q = $itor(s); $display("conv back %f %f", r, q); r = s / 2; q = s / 2.0; $display("conv div %f %f", r, q);
    r = 1 ? s : 2.5; $display("conv tern %f %b %b", r, s < -6.5, u > s + 0.0); s = -1; r = 0.0; #1 $display("conv net %0d %b", cont, real_gt);
    r = 3.3; #1 $display("conv net %0d %b", cont, real_gt); $display("conv rtoi %0d %0d", $rtoi(-2.9), $rtoi(r) - 5); if (r) $display("conv true");
    i = $random; $display("conv random %b", ($random % 5) < 5); $finish;
  end
endmodule
