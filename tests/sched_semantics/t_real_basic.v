// real variables: storage, arithmetic, comparison, conversion, functions.
module t_real_basic;
  real a, b, c; integer i; reg [63:0] bits; reg signed [7:0] s;
  initial begin
    a = 1.5; b = -0.25; c = a * b + 3; $display("real mix %f %g", c, a / b);
    i = 2.5; s = -7; c = s; $display("real round %0d %0d %f", i, $rtoi(-2.9), c);
    $display("real compare %b %b %b %b", a > b, a == 1.5, b >= 0.0, !a);
    bits = $realtobits(a); $display("real bits %h %f", bits, $bitstoreal(64'h4009_21fb_5444_2d18));
    c = 0; for (i = 0; i < 10; i = i + 1) c = c + 0.1; $display("real sum %e %b", c, c == 1.0);
    $display("real functions %f %f %f %f", $sqrt(2.0), $sin(1.0), $exp(1.0), $pow(2.0, 0.5));
    #1 b = a > 1 ? a : 2; $display("real choice %f", b);
    #1 $finish;
  end
endmodule
