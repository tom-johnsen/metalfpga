// modes: 4state
module sub #(parameter W = 4)(input [W-1:0] a, output [W-1:0] y);
 function [W-1:0] g(input [W-1:0] v); case (v[1:0]) 0: g = ~v; 1, 2: g = v + 1; default: g = 0; endcase endfunction
 assign y = g(a);
endmodule
module t_cfun; reg [11:0] a; wire [11:0] y; sub #(12) s(a, y);
 function [2:0] z(input [7:0] v); casez (v) 8'b1???????: z = 7; 8'b01??????: z = 6; 8'b0000_0001: z = 1; default: z = 0; endcase endfunction
 wire [2:0] p = z(a[7:0]);
 initial begin a = 12'hf00; #1 $display("c a %h %d", y, p); a = 12'h8c2; #1 $display("c b %h %d", y, p); a = 12'h043; #1 $display("c c %h %d", y, p); a = 1; #1 $display("c d %h %d", y, p); end
endmodule
