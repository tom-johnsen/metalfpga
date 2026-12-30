// A non-blocking write counts although it brings back the value from the start
// of the time step, and only the bits it names are written.
module t_nba_same_value;
  reg [7:0] a, b; reg [79:0] w; reg [39:0] q; real r; integer i; reg [3:0] h, l;
  initial begin
    a = 8'h11; w = 80'h1; q = 40'h1; r = 1.5; i = 1; #1;
    a = 8'h22; a <= 8'h11; w = 80'h2; w <= 80'h1; q = 40'h2; q <= 40'h1; r = 2.5; r <= 1.5;
    #1 $display("nba back %h %h %h %f", a, w, q, r);
    a[3:0] <= 4'h1; a = 8'hff; #1 $display("nba low %h", a);
    a[7:4] <= 4'h3; a[3:0] <= 4'h9; a = 8'h00; #1 $display("nba both %h", a);
    w[79:76] <= 4'h0; w[i +: 3] <= 3'b000; w = ~80'h0; #1 $display("nba wide %h", w);
    a = 8'h5a; a[i] <= 1'b1; a[0] <= 1'b0; a = 8'h00; #1 $display("nba bit %h", a);
    a = 0; a[i] <= 1'b1; $display("nba not yet %h", a); #1 $display("nba index %h", a);
    a[i +: 2] <= 2'b00; w[i + 70] <= 1'b0; $display("nba not yet %h", a); #1 $display("nba index %h %h", a, w);
    a <= #2 8'h0; #1 a = 8'h77; #1; a = 8'h66; #1 $display("nba later %h", a);
    b = 5; a[3:0] <= #1 b; a = 8'hf5; #1 a = 8'h3c; #1 $display("nba later part %h", a);
    h = 6; l = 5; h = #1 5; l = 6; h <= l; l <= h; #1 $display("nba swap %h %h", h, l);
    $finish;
  end
endmodule
