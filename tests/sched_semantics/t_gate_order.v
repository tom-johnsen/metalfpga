// No loop: an assign that reads a vector whose bits are assigned one by one.
module t_gate_order;
  reg [3:0] a;
  wire [3:0] v, c;
  wire all, seen;
  assign all = &v;
  assign v[0] = a[0];
  assign v[1] = a[1] & v[0];
  assign v[2] = a[2] & v[1];
  assign v[3] = a[3] & v[2];
  assign c[3] = a[3] ^ c[2];
  assign c[2] = a[2] ^ c[1];
  assign c[1] = a[1] ^ c[0];
  assign c[0] = a[0];
  assign seen = ^c;
  initial begin
    a = 4'b0111; #5 $display("order v=%b all=%b c=%b seen=%b", v, all, c, seen);
    a = 4'b1111; #5 $display("order v=%b all=%b c=%b seen=%b", v, all, c, seen);
    a = 4'b1101; #5 $display("order v=%b all=%b c=%b seen=%b", v, all, c, seen);
    $finish;
  end
endmodule
