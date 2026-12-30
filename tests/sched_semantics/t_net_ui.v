// modes: 4state
module t_net_ui;
  wire [5:0] a [0:2];
  assign a[0] = 5;
  reg [7:0] m [0:3];
  initial begin #1 $display("n %0d %b", a[0], a[1]);
  m[1] = 3;
  $display("n %0d %b", m[1], m[0]);
  end endmodule
