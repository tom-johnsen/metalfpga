module t_decl;
  reg clk = 0;
  always #5 clk = ~clk;
  reg r = 0;
  reg c;
  always @(posedge clk) if (c) r <= 1;
  initial begin
    #1 $display("decl t1 r=%b", r);
    #11 $display("decl t12 r=%b", r);
    $finish;
  end
endmodule
