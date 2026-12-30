`define ADD(a, b) ((a) + (b)) // a `comment with a backtick
`define ONE 1
/* and `another one
   over lines */
`define LONG(x) \
  x + \
  `ONE
`define PICK(v) v
module t_macros; reg [7:0] a, b; uwire [7:0] w = a;
  generate if (1) begin : g reg [3:0] r = 5; wire [3:0] q = r + 1; initial #2 $display("m g %0d %0d", r, q); end endgenerate
  initial begin
    a = `ADD(3,
             `ADD(4, 5)); b = `PICK({2'b01, 2'b10}); $display("m a %0d %0d `x %s", a, b, "`ONE"); // `nothing
    a = `LONG(7); b = 'h 1F; #1 $display("m b %0d %h %0d line %0d", a, b, w, `ADD(`ONE, 1)); a = #1 'h33; $display("m c %h", a);
  end
endmodule
