module t_feed; reg [7:0] m [0:1]; reg i; reg [15:0] s; integer f, r; wire [7:0] x = m[i] + 1; wire [15:0] y = s ^ x;
  initial begin i = 0; s = 0; m[0] = 1; m[1] = 2; #1 $display("f %0d %h", x, y); $readmemh("tests/sched_semantics/t_feed.hex", m); #1 $display("f %0d %h", x, y); i = 1; #1 $display("f %0d", x);
    f = $fopen("build/t_feed.txt", "w"); $fdisplay(f, "1234"); $fclose(f); f = $fopen("build/t_feed.txt", "r"); r = $fscanf(f, "%h", s); #1 $display("f %0d %h %h", r, s, y); end
endmodule
