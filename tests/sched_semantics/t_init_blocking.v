module t_init_blocking;
  reg clk = 0;
  always #5 clk = ~clk;
  reg rv;
  reg c;
  initial begin
    rv = 0;
  end
  always @(posedge clk) begin
    if (rv && c) rv = 0;
  end
  initial begin
    #12 $display("blocking rv=%b", rv);
    $finish;
  end
endmodule
