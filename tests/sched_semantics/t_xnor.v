// ~^ and ^~ between two values, and the negated reductions: always one bit.
module t_xnor;
  reg [3:0] a, b; reg [7:0] r; wire [3:0] s; wire c;
  assign s = a ~^ b; assign c = ~^a;
  initial begin
    a = 4'b1100; b = 4'b1010; #1 $display("xnor %b %b %b %b", s, a ^~ b, a ^ ~b, c);
    r = ~&a; $display("xnor %b", r); r = ~|a; $display("xnor %b", r); r = ~^a; $display("xnor %b", r); r = ^~a; $display("xnor %b", r);
    r = a ~^ b; $display("xnor %b", r); r = ~&4'hf + 1; $display("xnor %b", r); r = a ~^ b & 4'b0110 | 1; $display("xnor %b", r);
    if (~|a) $display("xnor no"); else $display("xnor yes"); $finish;
  end
endmodule
