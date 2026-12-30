// modes: 4state
module t_net_ar4;
  reg [99:0] m [3:1];
  real r [2:1];
  reg [2:0] i;
  reg [70:0] k;
  initial begin for (i = 1;
  i < 4;
  i = i + 1) m[i] = {i, 97'd5};
  r[1] = 1.5;
  r[2] = 2.5;
  for (i = 0;
  i < 5;
  i = i + 1) $display("n %h %f", m[i], r[i]);
  i = 3'bx;
  $display("n %h", m[i]);
  k = 2;
  $display("n %h", m[k]);
  k = 71'h40000000000000001;
  $display("n %h", m[k]);
  end endmodule
