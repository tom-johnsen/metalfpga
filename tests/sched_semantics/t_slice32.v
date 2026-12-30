// A slice of exactly 32 (or 64) bits out of something wider, put into something
// wide again.
module t_slice32;
  reg [79:0] a; reg [129:0] w; reg [63:0] q; reg [39:0] r; reg [31:0] s; reg signed [39:0] t; reg [6:0] i; wire [129:0] n; wire [39:0] m;
  assign n = a[44:13]; assign m = q[40:9];
  initial begin
    a = ~80'h0; q = ~64'h0; i = 13; #1 $display("slice %h %h", n, m);
    w = a[44:13]; $display("slice %h", w); w = a[i +: 32]; $display("slice %h", w); w = a[63:0]; $display("slice %h", w); w = a[79:16]; $display("slice %h", w);
    r = q[40:9]; $display("slice %h", r); r = q[i +: 32]; $display("slice %h", r); s = q; w = s; $display("slice %h", w); w = {1'b0, a[44:13]}; $display("slice %h", w);
    w = a[44:13] / 32'd3; $display("slice %h", w); w = a[44:13] + 1; $display("slice %h", w); t = $signed(a[44:13]); $display("slice %h", t); w = $signed(a[44:13]); $display("slice %h", w);
    if (a[44:13] == 32'hffffffff) $display("slice same"); w = a[44:13] >> 4; $display("slice %h", w); w = ~a[44:13]; $display("slice %h", w); w = a[44:13] ? a[31:0] : a[70:39]; $display("slice %h", w);
    $finish;
  end
endmodule
