module t_lastwins;
  reg clk = 0;
  always #5 clk = ~clk;
  reg [7:0] x = 8'h00;
  always @(posedge clk) begin
    x <= 8'h01;
    x <= 8'h02;
  end
  initial begin
    #7 $display("lastwins x=%h", x);
    $finish;
  end
endmodule
