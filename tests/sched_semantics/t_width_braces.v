// Braces around one value: its own width, and no sign.
module t_width_braces;
  reg [3:0] a, b;
  reg signed [3:0] x;
  reg [15:0] c;
  reg signed [15:0] s;
  wire [15:0] w;
  assign w = {a + b};
  initial begin
    a = 4'hf; b = 4'h3; x = -4'sd2;
    c = {a + b}; $display("braces sum %h", c);
    c = a + b; $display("braces none %h", c);
    c = {a * b}; $display("braces mul %h", c);
    c = {a ** b}; $display("braces pow %h", c);
    s = {x}; $display("braces sign %0d", s);
    s = x; $display("braces sign %0d", s);
    $display("braces less %b %b", {x} < 4'sd1, x < 4'sd1);
    #1 $display("braces wire %h %h", w, {{a[3:0]}});
    $finish;
  end
endmodule
