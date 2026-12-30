module a (output [5:0] o, input i); parameter [5:0] p = 0; parameter [5:0] q = 5'h11; assign o = i ? p : q; endmodule
module b (output [5:0] o0, o1, input i0, i1); a A (o0, i0); a B (o1, i1); endmodule
module t_defparam2; reg i0, i1; wire [5:0] o0, o1; defparam N.A.p = 4; defparam N.B.p = 5; defparam N.B.q = 6; b N (o0, o1, i0, i1);
 initial begin i0 = 0; i1 = 0; #1 $display("n %h %h", o0, o1); i0 = 1; i1 = 1; #1 $display("n %h %h", o0, o1); end endmodule
