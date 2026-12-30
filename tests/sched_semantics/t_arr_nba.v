module t_arr_nba;
  reg clk = 0;
  always #5 clk = ~clk;
  reg [7:0] regs [0:3];
  reg [7:0] r;
  always @(posedge clk) begin
    regs[1] <= 8'h5a;
    r <= 8'h33;
  end
  initial begin
    #12 $display("arrnba regs1=%h r=%h", regs[1], r);
    $finish;
  end
endmodule
