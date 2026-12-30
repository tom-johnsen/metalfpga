module t_wide;
  reg [79:0] r, x, y; wire [79:0] c, d; reg [71:0] s;
  assign c = x & y;
  assign d[39:0] = x[39:0];
  assign d[79:40] = y[79:40];
  initial begin
    r = {20{4'h6}}; x = {80{1'b1}}; y = {20{4'h6}}; s = {18{4'ha}};
    #5 $display("wide r=%h", r);
    $display("wide x=%h y=%h", x, y);
    $display("wide c=%h", c);
    $display("wide d=%h", d);
    $display("wide s=%h", s);
    $display("wide bits %b %b %b", c[79:72], x[79], y[65:62]);
    $finish;
  end
endmodule
