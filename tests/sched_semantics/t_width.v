// Operands of a comparison are as wide as the widest of them, on both sides.
module t_width;
  reg [15:0] a, b; reg [16:0] s; reg [7:0] c; reg signed [7:0] x; reg signed [8:0] y;
  wire w1, w2, w3;
  reg r;
  assign w1 = (s == a + b);
  assign w2 = (s > a - b);
  assign w3 = (a + b) >= s;
  initial begin
    a = 16'hffff; b = 16'h0001; s = 17'h10000; c = 8'hf0; x = -8'sd100; y = 9'sd156;
    #1 $display("width %b %b %b %b %b", s == a + b, a + b == s, s != a + b, s === a + b, s < a + b);
    $display("width wires %b %b %b", w1, w2, w3);
    $display("width case %b", (c << 1) == 9'h1e0);
    $display("width not %b neg %b", ~c == 16'hff0f, -c == 16'hff10);
    $display("width tern %b", (r ? a + b : a + b) == s);
    $display("width signed %b %b", x - 8'sd100 == -200, y == -x + 9'sd56);
    if (s == a + b) $display("width if yes"); else $display("width if no");
    r = (s == a + b) && ((c + c) > 9'd400); $display("width reg %b", r);
    $display("width shift %b", ((a + b) >> 1) == 17'h08000);
    $display("width int %b", a + b == 65536);
    case (a + b) 17'h10000: $display("width sel wide"); 16'h0000: $display("width sel narrow"); default: $display("width sel none"); endcase
    $finish;
  end
endmodule
