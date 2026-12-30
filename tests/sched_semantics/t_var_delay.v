// Delay given by a variable (#regr): runs through the CallGroup fallback.
module t_var_delay;
  integer regr;
  reg [7:0] seen;
  initial begin
    regr = 5;
    seen = 8'h00;
    #regr seen = 8'h11;
    #regr regr = regr + 1;
  end
  initial begin
    #6 $display("var_delay t6 seen=%h regr=%0d", seen, regr);
    #6 $display("var_delay t12 seen=%h regr=%0d", seen, regr);
    $finish;
  end
endmodule
