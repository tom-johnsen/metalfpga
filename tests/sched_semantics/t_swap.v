module t_swap;
  reg clk = 0;
  always #5 clk = ~clk;
  reg [7:0] a = 8'h01;
  reg [7:0] b = 8'h02;
  always @(posedge clk) begin
    a <= b;
    b <= a;
  end
  initial begin
    #7 $display("swap t7 a=%h b=%h", a, b);
    #10 $display("swap t17 a=%h b=%h", a, b);
    $finish;
  end
endmodule
