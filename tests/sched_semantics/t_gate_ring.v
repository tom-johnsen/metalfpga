// A ring oscillator, a delayed C-element pipeline and a latch: loops with time in them.
module cdel(input a, input b, input rst, output q);
  parameter D = 2;
  assign #(D) q = ~rst & ((a & b) | (q & (a | b)));
endmodule
module t_gate_ring;
  reg en, rst, s, r; wire r1, r2, r3, c0, c1, c2, q, qn; integer edges, tokens;
  nand #2 i1(r1, r3, en); not #3 i2(r2, r1); not #(4, 6) i3(r3, r2);
  cdel #(3) s0(~c2, ~c1, rst, c0); cdel s1(c0, ~c2, rst, c1); cdel #(5) s2(c1, ~c0, rst, c2);
  nor #2 l1(q, r, qn), l2(qn, s, q);
  always @(posedge r3) edges = edges + 1;
  always @(c2) if (!rst) begin tokens = tokens + 1; if (tokens < 9) $display("ring token %0d at %0t", tokens, $time); end
  initial begin
    edges = 0; tokens = 0; en = 0; rst = 1; s = 0; r = 1;
    #31 rst = 0; en = 1; r = 0;
    #10 $display("ring latch %b%b", q, qn); s = 1; #10 s = 0; #7 $display("ring latch %b%b", q, qn);
    #200 $display("ring edges=%0d tokens=%0d", edges, tokens); en = 0; #40 $display("ring rest %b%b%b", r1, r2, r3);
    $finish;
  end
endmodule
