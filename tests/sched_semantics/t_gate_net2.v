// Random, made by a script; Icarus knows the right answers.
module t_gate_net2;
  reg rst, i0, i1, i2, i3, i4; integer t;
  wire n0, n1, n2, n3, n4, n5, n6, n7, n8, n9, n10, n11, n12, n13, n14, n15, n16, n17, n18, n19, n20, n21;
  xnor #(956, 276) (n0, i0, i1);
  nor #(724, 140) (n1, i4, i4, i3);
  wire [3:0] v2; assign #624 v2 = {n1, i3, n1, n1} + 4'd3; assign n2 = ^v2;
  assign #(376, 140) n3 = rst ? 1'b0 : (n0 & i0) | (n3 & (n0 | i0));
  not #536 (n4, n0);
  and #284 (n5, i3, i4);
  assign #(288, 560) n6 = rst ? 1'b0 : (n2 & n5) | (n6 & (n2 | n5));
  xnor #912 (n7, i2, n6);
  not #836 (n8, n6);
  xor #(612, 616) (n9, n8, n3);
  xnor #(684, 844) (n10, i1, n8);
  xnor #(936, 820) (n11, n9, i1);
  buf #(420, 412) (n12, i0);
  assign #(632, 620) n13 = rst ? 1'b0 : (i2 & i4) | (n13 & (i2 | i4));
  wire [3:0] v14; assign #316 v14 = {i0, n11, n9, i0} + 4'd3; assign n14 = ^v14;
  assign #(740, 180) n15 = (n13 ^ n14) & ~n11;
  nor #864 (n16, n12, i2);
  assign #(212, 876) n17 = (n12 ^ i0) & ~n11;
  nor #(164, 536) (n18, i4, n13);
  nand #356 (n19, n10, n15, n15);
  wire [3:0] v20; assign #124 v20 = {n12, n11, n11, n12} + 4'd3; assign n20 = ^v20;
  nand #(856, 292) (n21, n17, n16, n14);
  initial begin rst = 1; i0 = 0; i1 = 0; i2 = 0; i3 = 0; i4 = 0; #20000 rst = 0; #10000;
    for (t = 0; t < 70; t = t + 1) begin
      case (t) 0: begin i3 = ~i3; i1 = ~i1; end 1: begin i1 = ~i1; i0 = ~i0; end 2: begin i0 = ~i0; i4 = ~i4; end 7: begin i1 = ~i1; i3 = ~i3; end 9: begin i4 = ~i4; i2 = ~i2; end 15: begin i2 = ~i2; end 18: begin i2 = ~i2; i3 = ~i3; end 19: begin i4 = ~i4; end 21: begin i0 = ~i0; end 22: begin i0 = ~i0; i1 = ~i1; end 28: begin i1 = ~i1; end 31: begin i3 = ~i3; end 35: begin i4 = ~i4; end 37: begin i1 = ~i1; end 38: begin i3 = ~i3; end 39: begin i2 = ~i2; end 40: begin i4 = ~i4; end 47: begin i4 = ~i4; end 49: begin i2 = ~i2; i3 = ~i3; end 50: begin i4 = ~i4; i0 = ~i0; end 54: begin i0 = ~i0; end 58: begin i3 = ~i3; i1 = ~i1; end default: ; endcase
      #151 $display("net %0d %b", t, {n0, n1, n2, n3, n4, n5, n6, n7, n8, n9, n10, n11, n12, n13, n14, n15, n16, n17, n18, n19, n20, n21}); #149;
    end
    $finish;
  end
endmodule
