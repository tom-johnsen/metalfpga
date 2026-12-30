// modes: 4state
module t_net_rs1;
  reg g;
  wire w, q;
  pullup (w);
  bufif1 (w, 1'b1, g);
  pmos (q, w, 1'b0);
  bufif0 (q, 1'b0, g);
  initial begin g = 1;
  #1 $display("n %b %b", q, w);
  g = 0;
  #1 $display("n %b %b", q, w);
  end endmodule
