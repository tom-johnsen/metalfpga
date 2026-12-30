module t_text;
  reg [39:0] s; reg [8*12:1] t; reg [7:0] c; integer i;
  initial begin
    s = "abc"; $display("s a [%s] [%0s] %h", s, s, s);
    c = s[7:0]; s = {s[23:0], "xy"}; $display("s b %c %d [%s]", c, c, s);
    $display("s c \\ \" %% \101 [%s] [%0s]", 32'h00004142, 32'h41004200);
    t = "hello world"; $display("s d [%s] [%14s] [%-14s] [%0s]", t, t, t, t);
    i = -7; $display("s e %0d %0d %0d %0d", -i ** 2, 2 ** 3 ** 2, -2 ** 2, 2 * 3 ** 2);
    $display("s f %0d", 1); for (i = 0; i < 1500; i = i + 1) $display("s g %0d", i);
  end
endmodule
