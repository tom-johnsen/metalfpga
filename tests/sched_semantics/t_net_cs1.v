module t_net_cs1;
  reg signed [2:0] v;
  initial begin v = 3'sb110;
  case (v) 4'sb0100: $display("n 1");
  3'sb100: $display("n 2");
  2'sb10: $display("n 3");
  default: $display("n 4");
  endcase case (v) 4'b1100: $display("n 1");
  3'sb100: $display("n 2");
  2'sb10: $display("n 3");
  default: $display("n 4");
  endcase case (v) 4'sb1110: $display("n 1");
  default: $display("n 4");
  endcase end endmodule
