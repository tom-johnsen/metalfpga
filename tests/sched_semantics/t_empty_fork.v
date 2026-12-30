// A fork with no branches is a no-op; a wait on an undriven input never wakes.
module t_empty_fork(input in);
  reg [7:0] after = 8'h00;
  always @(in) after = 8'hee;
  initial begin
    #2 fork : f
      reg hold;
    join
    after = 8'h42;
    #3 $display("empty_fork t5 after=%h", after);
    $finish;
  end
endmodule
