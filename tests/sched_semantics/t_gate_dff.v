// An edge-triggered flip-flop of six NANDs (7474) used as a counter bit, and
// a loop that passes through a combinational always block.
module dff(input clk, input d, input rn, output q, output qn);
  wire a, b, s, r;
  nand g1(a, b, s);
  nand g2(s, a, clk, rn);
  nand g3(r, s, clk, b);
  nand g4(b, r, d, rn);
  nand g5(q, s, qn);
  nand g6(qn, q, r, rn);
endmodule
module t_gate_dff;
  reg clk, rn;
  wire q0, q0n, q1, q1n;
  reg m;
  wire keep;
  reg en, d;
  dff f0(clk, q0n, rn, q0, q0n);
  dff f1(q0n, q1n, rn, q1, q1n);
  always @* begin
    if (en) m = d; else m = keep;
  end
  assign keep = m;
  integer i;
  initial begin
    clk = 0; rn = 0; en = 1; d = 1;
    #5 rn = 1; en = 0;
    for (i = 0; i < 9; i = i + 1) begin
      d = i[0];
      #5 clk = 1; #1 $display("dff %0d high q=%b%b keep=%b", i, q1, q0, keep);
      #5 clk = 0; #1 $display("dff %0d low  q=%b%b keep=%b", i, q1, q0, keep);
      en = (i == 4); #1 en = 0;
    end
    $finish;
  end
endmodule
