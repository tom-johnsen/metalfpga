// modes: 4state
module t_net_ps2;
  reg [7:0] p;
  reg [2:0] v;
  reg [99:0] w;
  reg [6:0] b;
  integer i;
  initial begin p = 8'h5a;
  for (i = -2;
  i < 9;
  i = i + 1) begin v = i;
  $display("n %b %b %b", p[i +: 3], p[i -: 3], p[v +: 3]);
  end w = {25{4'h9}};
  b = 97;
  $display("n %b", w[b +: 6]);
  end endmodule
