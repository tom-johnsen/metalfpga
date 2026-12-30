module t_init_t;
  reg clk = 0;
  always #5 clk = ~clk;
  reg rv;
  reg c;
  initial begin
    rv = 0;
  end
  always @(posedge clk) begin
    if (rv && c) rv <= 0;
  end
  initial begin
    #1 $display("t1 rv=%b", rv);
    #5 $display("t6 rv=%b", rv);
    #6 $display("t12 rv=%b", rv);
    $finish;
  end
endmodule
