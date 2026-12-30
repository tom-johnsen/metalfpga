// modes: 4state
module t_net_wb;
  wire [3:0] w [0:300];
  genvar i;
  generate for (i = 0;
  i < 300;
  i = i + 2) begin : g assign w[i] = i;
  end endgenerate integer k;
  initial begin #1 for (k = 296;
  k < 301;
  k = k + 1) $display("n %0d %b", k, w[k]);
  end endmodule
