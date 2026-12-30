// Cross-coupled gates: one pass over the assigns is not enough to settle.
module t_gate_latch;
  reg s, r, sn, rn, d, en;
  wire q, qn, p, pn, l;
  nor g1(q, r, qn);
  nor g2(qn, s, q);
  nand g3(p, sn, pn);
  nand g4(pn, rn, p);
  assign l = en ? d : l;
  initial begin
    s = 0; r = 1; sn = 1; rn = 0; en = 1; d = 0;
    #5 $display("latch reset  q=%b qn=%b p=%b pn=%b l=%b", q, qn, p, pn, l);
    r = 0; rn = 1; en = 0; d = 1;
    #5 $display("latch hold0  q=%b qn=%b p=%b pn=%b l=%b", q, qn, p, pn, l);
    s = 1; sn = 0; en = 1;
    #5 $display("latch set    q=%b qn=%b p=%b pn=%b l=%b", q, qn, p, pn, l);
    s = 0; sn = 1; en = 0; d = 0;
    #5 $display("latch hold1  q=%b qn=%b p=%b pn=%b l=%b", q, qn, p, pn, l);
    #50 $display("latch later  q=%b qn=%b p=%b pn=%b l=%b", q, qn, p, pn, l);
    r = 1; rn = 0;
    #5 $display("latch reset2 q=%b qn=%b p=%b pn=%b l=%b", q, qn, p, pn, l);
    $finish;
  end
endmodule
