// Gate loops in a net of more than 64 bits, driven and seen through narrow ones.
module t_gate_wide;
  reg [7:0] a, b;
  reg rst;
  wire [79:0] x, y, w;
  wire [7:0] lo, hi, mix;
  assign x = {10{a}};
  assign y = {10{b}};
  assign w = {80{~rst}} & ((x & y) | (w & (x | y)));
  assign lo = w[7:0];
  assign hi = w[79:72];
  assign mix = w[71:64] ^ w[39:32];
  initial begin
    rst = 1; a = 0; b = 0;
    #5 rst = 0; a = 8'hf5; b = 8'h3b;
    #5 $display("wide lo=%h hi=%h mix=%h", lo, hi, mix);
    a = 8'h30; b = 8'h0f;
    #5 $display("wide lo=%h hi=%h mix=%h", lo, hi, mix);
    a = 8'h00; b = 8'h20;
    #5 $display("wide lo=%h hi=%h mix=%h", lo, hi, mix);
    b = 0;
    #5 $display("wide lo=%h hi=%h mix=%h", lo, hi, mix);
    $finish;
  end
endmodule
