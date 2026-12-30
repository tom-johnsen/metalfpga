// The right side of an assignment to a concatenation is read once, before
// anything is written.
module t_concat_swap;
  reg [3:0] a, b, c;
  reg [7:0] w;
  reg [79:0] p, q;
  reg signed [3:0] s;
  integer i;
  reg [3:0] m [0:3];
  initial begin
    a = 1; b = 2; c = 3;
    {a, b} = {b, a}; $display("swap %h %h", a, b);
    {a, b, c} = {b, c, a}; $display("swap turn %h %h %h", a, b, c);
    {a[1:0], b[3:2]} = {b[3:2], a[1:0]}; $display("swap parts %b %b", a, b);
    w = 8'h5a; {w[3:0], w[7:4]} = w; $display("swap nibbles %h", w);
    {a, b} = a + b; $display("swap sum %h %h", a, b);
    p = 80'h0123456789abcdef0123; q = 80'hfedcba98765432100000;
    {p, q} = {q, p}; $display("swap wide %h %h", p, q);
    s = -4'sd3; {a, b} = s; $display("swap sign %h %h", a, b);
    i = 1; m[1] = 4'h7; m[2] = 4'h9; {m[i], m[i + 1]} = {m[i + 1], m[i]}; $display("swap array %h %h", m[1], m[2]);
    a = 5; b = 6; {a, b} = #3 {b, a}; $display("swap later %0t %h %h", $time, a, b);
    {a, b} <= {b, a}; #1 $display("swap nba %h %h", a, b);
    for (i = 0; i < 3; i = i + 1) {a, b, c} = {b, c, a}; $display("swap loop %h %h %h", a, b, c);
    $finish;
  end
endmodule
