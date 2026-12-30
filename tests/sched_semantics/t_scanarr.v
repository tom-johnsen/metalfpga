module t_scanarr; integer f, r, i, j; reg [15:0] m [0:3]; reg [31:0] w; reg [8*8:1] name; reg [7:0] line [0:1];
  function [7:0] twice(input [7:0] a); begin twice = a * 2; $display("c in twice %0d", a); end endfunction
  initial begin name = "scan"; f = $fopen({"build/", "t_", "s.txt"}, "w"); for (i = 0; i < 4; i = i + 1) $fdisplay(f, "%0h %0d", i * 16 + 5, i); $fclose(f);
    f = $fopen("build/t_s.txt", "r"); w = 0; for (i = 0; i < 4; i = i + 1) begin j = i % 2; r = $fscanf(f, "%h %d", m[i], line[j]); $display("c a%0d %0d %h", i, r, m[i]); end $fclose(f);
    $display("c b %0d", line[1]); r = $sscanf("7 9", "%d %d", line[1], line[0]); $display("c c %0d %0d %0d", r, line[1], line[0]); $display("c d %0d", twice(21)); end
endmodule
