module t_late;
  reg clk = 0;
  always #5 clk = ~clk;
  reg r;
  reg c = 0;
  always @(posedge clk) if (c) r <= 1;
  initial begin
    #7 r = 0;
    #1 $display("late t8 r=%b", r);
    #10 $display("late t18 r=%b", r);
    $finish;
  end
endmodule
