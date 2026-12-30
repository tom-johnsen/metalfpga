// modes: 4state
module t_net_ar3;
  wire [3:0] w [1:0];
  assign w[1] = 4'h9;
  assign w[0][3:2] = 2'b10;
  initial begin #1 $display("n %b %b", w[1], w[0]);
  end endmodule
