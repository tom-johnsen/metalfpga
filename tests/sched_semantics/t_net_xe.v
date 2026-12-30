module t_net_xe;
  wire signed [3:0] v [-2:2];
  genvar i;
  generate for (i = 2;
  i >= -2;
  i = i - 1) begin : g assign v[i] = i;
  end endgenerate integer j;
  reg [15:0] s;
  initial begin #1 for (j = -2;
  j <= 2;
  j = j + 1) begin $display("n %0d %d|", v[j], v[j]);
  $swrite(s, "%d", v[j]);
  $display("n %s", s);
  end end endmodule
