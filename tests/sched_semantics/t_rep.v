module t_rep;
  reg signed [7:0] x; reg [15:0] w; reg [3:0] n;
  initial begin
    x = -8'sd100; n = 4'b1001;
    #1 $display("rep %h %h %h", {{8{x[7]}}, x}, {8{x[7]}}, {4{n}});
    $display("rep %h %h %h", {x, {8{x[7]}}}, {3{n[3:2]}}, {2{n, 1'b0}});
    $display("rep %b %b", x[7], x[7:6]);
    w = {{8{x[7]}}, x}; $display("rep w=%h", w);
  end
endmodule
