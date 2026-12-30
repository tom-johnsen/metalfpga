module t_net_yb3;
  reg [199:0] big;
  reg signed [70:0] s;
  real r;
  integer i;
  initial begin big = 1;
  s = -9;
  r = s;
  $display("n %f %f", r, s * 0.5);
  if (s < -8.5) $display("n lt");
  i = s;
  $display("n %0d %0d %0d", i, s ** 2, s >>> 2);
  case (s) -9: $display("n nine");
  default: $display("n other");
  endcase $display("n %0d", (i > s) ? s : i);
  $display("n %h", big | s);
  end endmodule
