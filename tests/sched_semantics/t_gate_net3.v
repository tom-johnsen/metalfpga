// Random, made by a script; Icarus knows the right answers.
module t_gate_net3;
  reg rst, i0, i1, i2, i3, i4; integer t;
  wire n0, n1, n2, n3, n4, n5, n6, n7, n8, n9, n10, n11, n12, n13, n14, n15, n16, n17, n18, n19, n20, n21;
  nand #480 (n0, i3, i4);
  xor #668 (n1, i3, i0);
  not #756 (n2, i1);
  not #(860, 116) (n3, i2);
  assign #(144, 412) n4 = i1 ? i2 : i3;
  buf #(712, 840) (n5, i4);
  not #(508, 848) (n6, n3);
  or #140 (n7, n5, n0, n3);
  assign #976 n8 = (i1 ^ n5) & ~i3;
  xnor #648 (n9, i4, n6, i0);
  xor #(724, 788) (n10, n6, i1);
  assign #(208, 832) n11 = n7 ? n10 : i0;
  xor #392 (n12, i1, i4);
  or #524 (n13, n11, n5);
  and #(720, 732) (n14, n11, i4);
  xor #(620, 344) (n15, i0, n11);
  assign #(136, 304) n16 = rst ? 1'b0 : (n8 & n8) | (n16 & (n8 | n8));
  nand #(808, 144) (n17, n12, i0);
  not #(488, 572) (n18, n14);
  assign #800 n19 = n16 ? i1 : i4;
  not #(752, 840) (n20, i3);
  assign #412 n21 = rst ? 1'b0 : (n16 & n18) | (n21 & (n16 | n18));
  initial begin rst = 1; i0 = 0; i1 = 0; i2 = 0; i3 = 0; i4 = 0; #20000 rst = 0; #10000;
    for (t = 0; t < 70; t = t + 1) begin
      case (t) 1: begin i0 = ~i0; end 3: begin i2 = ~i2; i3 = ~i3; end 8: begin i4 = ~i4; i2 = ~i2; end 17: begin i2 = ~i2; end 20: begin i2 = ~i2; end 21: begin i4 = ~i4; i2 = ~i2; end 22: begin i3 = ~i3; i0 = ~i0; end 24: begin i4 = ~i4; end 26: begin i2 = ~i2; end 29: begin i2 = ~i2; end 31: begin i2 = ~i2; end 37: begin i3 = ~i3; end 38: begin i0 = ~i0; end 39: begin i2 = ~i2; i1 = ~i1; end 40: begin i1 = ~i1; i0 = ~i0; end 43: begin i1 = ~i1; i3 = ~i3; end 44: begin i1 = ~i1; i0 = ~i0; end 48: begin i4 = ~i4; end 50: begin i2 = ~i2; end 51: begin i2 = ~i2; end 55: begin i0 = ~i0; i2 = ~i2; end 57: begin i3 = ~i3; end default: ; endcase
      #151 $display("net %0d %b", t, {n0, n1, n2, n3, n4, n5, n6, n7, n8, n9, n10, n11, n12, n13, n14, n15, n16, n17, n18, n19, n20, n21}); #149;
    end
    $finish;
  end
endmodule
