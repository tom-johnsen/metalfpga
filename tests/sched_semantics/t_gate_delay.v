// Delays of gates, assigns and nets: rise and fall, short pulses, a chain.
module t_gate_delay;
  parameter D = 8;
  reg a, b; reg [7:0] v;
  wire n1, n2, n3, n4, o, chain1, chain2; wire [7:0] w, x;
  wire net_a; wire decl; wire late;
  not #6 g1(n1, a);
  nand #(4, 10) g2(n2, a, b);
  and #(D) g3(n3, a, b);
  or #(4, 8) g4(n4, a, b);
  xor g5(o, a, b);
  assign #8 w = v + 8'd1;
  assign #(D/2) x = ~v;
  assign #6 net_a = a; assign #4 decl = a & b;
  assign #4 late = b;
  buf #2 c1(chain1, a), c2(chain2, chain1);
  integer t;
  initial begin
    a = 0; b = 0; v = 8'h10;
    #40;
    for (t = 0; t < 44; t = t + 1) begin
      case (t)
        0: a = 1; 10: begin b = 1; v = 8'h20; end 14: b = 0; 16: v = 8'h30; 18: v = 8'h40;
        24: a = 0; 25: a = 1; 26: b = 1; 34: begin a = 0; b = 0; end
      endcase
      #1 $display("gdelay %0d n=%b%b%b%b o=%b w=%h x=%h net=%b decl=%b late=%b chain=%b%b", t, n1, n2, n3, n4, o, w, x, net_a, decl, late, chain1, chain2);
      #1;
    end
    $finish;
  end
endmodule
