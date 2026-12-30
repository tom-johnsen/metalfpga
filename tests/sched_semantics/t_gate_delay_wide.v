// More than 64 bits with a delay.
module t_gate_delay_wide;
  reg [79:0] a;
  wire [79:0] n;
  wire [129:0] s;
  assign #6 n = ~a;
  assign #(8) s = {a[49:0], a} + 130'd1;
  initial begin
    a = 80'h0123456789abcdef0011;
    #20 $display("wdelay n=%h s=%h", n, s);
    a[79:76] = 4'hf;
    #5 $display("wdelay n=%h s=%h", n, s);
    #2 $display("wdelay n=%h s=%h", n, s);
    #2 $display("wdelay n=%h s=%h", n, s);
    $finish;
  end
endmodule
