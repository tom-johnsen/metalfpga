// %d signedness, format strings after the first argument, %v.
// (No X values printed: the suite also runs 2-state, where X reads as 0.)
module t_display_fmt;
  reg [7:0] u = 8'hff;
  reg signed [7:0] s = -8'sd3;
  integer n = -5;
  reg one = 1'b1;
  reg [3:0] q = 4'b1101;
  initial begin
    #1;
    $display("fmt_d %0d %0d %0d %0d %0d", u, s, n, one, 1'b1 == 1'b1);
    $display("fmt_multi ", "u=%h", u, " s=%0d", s);
    $display("fmt_v %v %v %v %h", one, u[0], q[2], q);
    $finish;
  end
endmodule
