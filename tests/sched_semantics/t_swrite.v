module t_swrite; reg [8*12:1] s, t; reg [7:0] c; reg [31:0] m [0:1]; integer i;
  initial begin
    $swrite(s, "%0d-%h", 12, 8'h5a); $display("s a [%0s] %h", s, s); $sformat(t, "%s|%b", s, 3'b101); $display("s b [%0s]", t);
    $swrite(c, "xyz"); $display("s c %c", c); $swriteh(s, 8'd255, " ", 4'd3); $display("s d [%0s]", s); $swrite(s, ""); $display("s e [%0s] %h", s, s);

  end
  initial begin $swrite(t, "other"); #1 $sformat(t, "%m %t", $time); $display("s h [%0s]", t); end
endmodule
