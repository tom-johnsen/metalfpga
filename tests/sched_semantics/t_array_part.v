// Parts of array elements, two dimensions, and an array of one.
module t_array_part; reg [7:0] m [0:3]; reg [7:0] g [0:1][0:2]; reg [7:0] one [0:0]; integer i;
initial begin m[2]=8'h20; g[1][2]=8'haa; one[0]=8'h5a; i=1; $display("part init %h %h %h", m[2], g[1][2], one[0]);
 m[2][i]=1'b1; $display("part bit %h", m[2]); m[2][i]=1'b0; m[2][3]=1'b1; $display("part bit %h", m[2]); g[1][i+1][3:0]=4'h5; $display("part two %h", g[1][2]); g[1][2][7]=0; $display("part two %h", g[1][2]); g[1][2]=8'h12; $display("part two %h", g[1][2]);
 one[0]=8'h11; $display("part one %h", one[0]); one[0]<=8'h22; #1 $display("part one %h", one[0]); one[0][3:0]=4'h7; $display("part one %h", one[0]); $finish; end endmodule
