module t_dnba;
  reg clk = 0;
  always #5 clk = ~clk;
  reg [7:0] y = 8'h00;
  always @(posedge clk) y <= #2 8'h44;
  initial begin
    #6 $display("dnba t6 y=%h", y);
    #2 $display("dnba t8 y=%h", y);
    $finish;
  end
endmodule
