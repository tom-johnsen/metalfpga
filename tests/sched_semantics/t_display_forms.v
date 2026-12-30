// Every form of $display and its relatives.
module t_display_forms;
  reg [7:0] a; reg signed [7:0] s; reg [79:0] w; reg b; reg signed [79:0] v; real r; time t; integer i;
  initial begin a = 5; s = -5; w = 77; i = 3; b = 1; v = -3; r = 2.5; t = 9;
    $display("disp ", a, b, s);
    $display("disp ", w, i, "abc", t);
    $display("disp ", r);
    $display("disp [%d] [%d] [%t] [%0t]", b, v, $time, $time);
    $display("disp [%d] [%12t]", t, t);
    $display("disp ",,a,,b);
    $display("disp [%h] [%0h] [%b] [%0b] [%o] [%0o]", a,a,a,a,a,a);
    $display("disp [%2d] [%1d] [%6h] [%s]", w, 8'd200, a, "x");
    $display("disp [%d] [%d]", 4'sd3, 1'b1 + 1'b1);
    $write("disp ", a, "\n");
    $displayh("disp ", a, s);
    $displayb("disp ", a);
    $displayo("disp ", a);
    $display("disp [%e] [%g] [%8.3f]", r, r, r);
    $display("disp [%d]", r);
    $display("disp [%5d] [%05d] [%-5d]", a, a, a);
    $display("disp %c%c [%5s] [%0s]", 8'h41, 8'h42, "ab", "ab");
    $finish; end
endmodule
