module t_net_uf;
  function [2:0] f(input signed [2:0] v);
  case (v) 4'sb0100: f = 1;
  3'sb100: f = 2;
  2'sb10: f = 3;
  default: f = 4;
  endcase endfunction reg signed [2:0] v;
  reg [2:0] r;
  initial begin v = -4;
  $display("n %0d %0d", f(v), f(-2));
  case (v) 4'b0100: r = 1;
  3'sb100: r = 2;
  default: r = 3;
  endcase $display("n %0d", r);
  case (v) 4'sb0100: r = 1;
  4'sb1100: r = 2;
  default: r = 3;
  endcase $display("n %0d", r);
  end endmodule
