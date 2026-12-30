// Random, made by a script; Icarus knows the right answers.
module t_gate_net1;
  reg rst, i0, i1, i2, i3, i4; integer t;
  wire n0, n1, n2, n3, n4, n5, n6, n7, n8, n9, n10, n11, n12, n13, n14, n15, n16, n17, n18, n19, n20, n21;
  xor #(224, 608) (n0, i2, i4);
  buf #132 (n1, i0);
  buf #(376, 840) (n2, i2);
  and #(124, 128) (n3, i1, i1, n0);
  not #(844, 132) (n4, n1);
  assign #340 n5 = rst ? 1'b0 : (i3 & n3) | (n5 & (i3 | n3));
  xor #(124, 528) (n6, n0, i3);
  assign #844 n7 = (i1 ^ i4) & ~n0;
  wire [3:0] v8; assign #616 v8 = {i2, n4, i2, i2} + 4'd3; assign n8 = ^v8;
  assign #296 n9 = (n6 ^ n8) & ~i4;
  not #704 (n10, n8);
  not #528 (n11, n5);
  assign #856 n12 = (n11 ^ i2) & ~i3;
  nand #636 (n13, i1, n12);
  xor #(824, 972) (n14, n5, n12);
  nand #(616, 336) (n15, n12, i1);
  nor #516 (n16, n15, i4);
  assign #(664, 724) n17 = (n13 ^ n15) & ~n12;
  wire [3:0] v18; assign #628 v18 = {n9, n15, i3, n9} + 4'd3; assign n18 = ^v18;
  assign #(312, 540) n19 = rst ? 1'b0 : (i3 & n12) | (n19 & (i3 | n12));
  assign #(668, 308) n20 = n18 ? i4 : n16;
  xnor #528 (n21, n18, n19);
  initial begin rst = 1; i0 = 0; i1 = 0; i2 = 0; i3 = 0; i4 = 0; #20000 rst = 0; #10000;
    for (t = 0; t < 70; t = t + 1) begin
      case (t) 0: begin i1 = ~i1; i2 = ~i2; end 1: begin i4 = ~i4; end 2: begin i2 = ~i2; end 4: begin i0 = ~i0; i1 = ~i1; end 5: begin i2 = ~i2; end 11: begin i2 = ~i2; end 14: begin i3 = ~i3; i2 = ~i2; end 16: begin i3 = ~i3; i0 = ~i0; end 21: begin i2 = ~i2; end 28: begin i2 = ~i2; i3 = ~i3; end 29: begin i2 = ~i2; end 35: begin i2 = ~i2; end 37: begin i4 = ~i4; end 38: begin i0 = ~i0; i1 = ~i1; end 39: begin i3 = ~i3; end 40: begin i0 = ~i0; end 46: begin i3 = ~i3; end 49: begin i4 = ~i4; i1 = ~i1; end 50: begin i1 = ~i1; i0 = ~i0; end 51: begin i4 = ~i4; i2 = ~i2; end 54: begin i0 = ~i0; i2 = ~i2; end 59: begin i1 = ~i1; end default: ; endcase
      #151 $display("net %0d %b", t, {n0, n1, n2, n3, n4, n5, n6, n7, n8, n9, n10, n11, n12, n13, n14, n15, n16, n17, n18, n19, n20, n21}); #149;
    end
    $finish;
  end
endmodule
