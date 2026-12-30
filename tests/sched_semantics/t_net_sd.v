// modes: 4state
module t_net_sd;
  time t [0:3];
  integer i;
  reg [2:0] res [0:7];
  reg [2:0] in [0:7];
  reg [7:0] d [0:6];
  time u;
  initial begin for (i = 0;
  i < 4;
  i = i + 1) begin #1 t[i] = $time - 1;
  end $display("n %0d %0d %0d", t[0], t[3], t[1] + t[2]);
  if (t[2] !== 2) $display("n ne");
  d[7] = 1;
  $display("n %b", d[7]);
  u = t[3];
  $display("n %0t", u);
  end endmodule
