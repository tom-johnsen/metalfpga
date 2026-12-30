// Non-blocking writes to array elements and to parts of them.
module t_nba_array_part;
  reg [7:0] m [0:3]; reg [79:0] w [0:1]; reg [7:0] g [0:1][0:2]; reg [7:0] one [0:0]; integer i;
  initial begin
    for (i = 0; i < 4; i = i + 1) m[i] = 8'h10 * i; w[0] = 0; w[1] = ~80'h0; g[1][2] = 8'haa; one[0] = 8'h5a; i = 1; #1;
    m[1] = 8'h55; m[i] <= 8'h10; $display("arr now %h", m[1]); #1 $display("arr %h %h", m[1], m[2]);
    m[1][3:0] <= 4'h1; m[2][i] <= 1'b1; m[3][i +: 2] <= 2'b11; #1 $display("arr part %h %h %h", m[1], m[2], m[3]);
    m[i][7:4] <= 4'h7; m[i][3:0] <= 4'h9; #1 $display("arr both %h", m[1]);
    w[0][71:64] <= 8'h77; w[i][3:0] <= 0; #1 $display("arr wide %h %h", w[0], w[1]);
    g[1][i + 1][3:0] <= 4'h5; #1 $display("arr two %h", g[1][2]);
    one[0] = 8'h11; one[0] <= 8'h5a; #1 $display("arr one %h", one[0]);
    m[9] <= 8'hff; m[i] <= #2 8'h42; #1 $display("arr wait %h", m[1]); #2 $display("arr late %h", m[1]);
    $finish;
  end
endmodule
