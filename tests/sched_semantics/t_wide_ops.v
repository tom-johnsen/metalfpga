// Values of more than 64 bits with four states: storage, x, z, and operators.
module t_wide_ops;
  reg [79:0] a, b; reg [127:0] q; reg [71:0] m [0:3]; reg [79:0] n; reg clk; reg [6:0] i;
  wire [79:0] s, t; wire [159:0] cc;
  assign s = a + b; assign t = a ^ {b[39:0], b[79:40]}; assign cc = {a, b};
  always @(posedge clk) n <= a - b;
  initial begin
    clk = 0; #1;
    a = 80'h0123_4567_89ab_cdef_fedc; b = 80'hffff_0000_ffff_0000_1111; q = {64'd1, 64'd2};
    m[0] = 72'h12_3456789a_bcdef012; m[3] = {8'h5a, 64'h0};
    #1 clk = 1;
    #1 $display("ops s=%h t=%h", s, t);
    $display("ops cc=%h", cc);
    $display("ops n=%h q=%h", n, q);
    $display("ops m0=%h m3=%h", m[0], m[3]);
    $display("ops cmp %b %b %b %b", a < b, a == b, a != b, a >= b);
    $display("ops red %b %b %b", &a, |a, ^a);
    $display("ops shl=%h", a << 12); $display("ops shr=%h", a >> 68);
    i = 7'd70; $display("ops bit %b %b", a[i], b[79:72]);
    a[79:76] = 4'b1010; $display("ops a=%h b=%b", a, a[79:70]);
    a = 80'd1 << 79; $display("ops top=%h dec=%0d", a, a);
    n = ~a; $display("ops not=%h", n);
    q = q * 3; $display("ops q=%h", q);
   
    $finish;
  end
endmodule
