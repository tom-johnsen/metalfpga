// modes: 4state
module t_net_x1;
  reg a;
  parameter P = 3'bx00 == 3'bx00;
  parameter Q = !1'bx;
  initial begin a = !1'bx;
  $display("n %b %b %b %b", 1'bx !== !1'bx, P !== 1'bx, Q !== 1'bx, a !== 1'bx);
  a = 1'bx;
  a = !a;
  $display("n %b", a !== 1'bx);
  a = 1'bx & 1'b1;
  $display("n %b %b", a === 1'bx, (1'bx & 1'b1) === 1'bx);
  a = 1'bz;
  $display("n %b %b", a & a, (a & a) === 1'bx);
  end endmodule
