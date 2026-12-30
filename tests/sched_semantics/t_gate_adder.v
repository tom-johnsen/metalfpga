// The carries of a generated adder: bits of one net that nothing else reads.
module ripple(input [15:0] a, input [15:0] b, output [16:0] s);
  wire [16:0] c;
  assign c[0] = 1'b0;
  genvar i;
  generate for (i = 0; i < 16; i = i + 1) begin : g
    assign s[i] = a[i] ^ b[i] ^ c[i];
    assign c[i+1] = (a[i] & b[i]) | (c[i] & (a[i] ^ b[i]));
  end endgenerate
  assign s[16] = c[16];
endmodule
module t_gate_adder;
  reg [15:0] a, b; wire [16:0] s; integer i;
  ripple u(a, b, s);
  initial begin
    a = 16'hffff; b = 16'h0001;
    for (i = 0; i < 12; i = i + 1) begin
      #5 $display("adder %0d %h+%h=%h", i, a, b, s);
      a = a * 16'd40503 + 16'd17; b = b * 16'd30029 + 16'd9;
    end
    $finish;
  end
endmodule
