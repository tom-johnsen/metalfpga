// By the standard; Icarus 12 does not follow the right side of assign and force.
// Expected: 1 9 9 6 13 13 7 5 21 6 6 99 99 99 2
module t_follow; reg [7:0] s, q, f; wire [7:0] w; reg [7:0] v; reg e; assign w = v + 1;
 task hold; assign q = s ^ 8'h0f; endtask
 initial begin s = 1; q = 0; v = 5; f = 0; #1 assign q = s; #1 $display("f a %0d", q); s = 9; #1 $display("f b %0d", q); q = 3; #1 $display("f c %0d", q); hold; #1 $display("f d %0d", q); s = 2; #1 $display("f e %0d", q);
  deassign q; s = 4; #1 $display("f f %0d", q); q = 7; #1 $display("f g %0d", q);
  force w = s + 1; #1 $display("f h %0d", w); s = 20; #1 $display("f i %0d", w); release w; #1 $display("f j %0d", w); s = 30; #1 $display("f k %0d", w);
  force q = 8'd99; #1 $display("f l %0d", q); q = 1; #1 $display("f m %0d", q); release q; #1 $display("f n %0d", q); q = 2; #1 $display("f o %0d", q); end endmodule
