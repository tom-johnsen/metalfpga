// Intra-assignment delays (blocking and nonblocking, incl. bit-select).
module t_delay_assign;
  reg c = 0;
  reg [7:0] r = 8'h00;
  reg [3:0] v = 4'h0;
  always c = #5 ~c;
  initial begin
    r <= #3 8'h5a;
    v[2] = #1 1'b1;
    #4 $display("delay_assign t4 c=%b r=%h v=%b", c, r, v);
    #8 $display("delay_assign t12 c=%b r=%h v=%b", c, r, v);
    $finish;
  end
endmodule
