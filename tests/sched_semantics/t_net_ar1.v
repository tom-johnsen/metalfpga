// modes: 4state
module t_net_ar1;
  reg mem [12:2];
  reg [7:0] v [2:5];
  reg [7:0] i;
  initial begin for (i = 0;
  i < 15;
  i = i + 1) mem[i] = ^i;
  for (i = 0;
  i < 8;
  i = i + 1) v[i] = i;
  for (i = 0;
  i < 5;
  i = i + 1) $display("n %0d %b %h", i, mem[i], v[i]);
  end endmodule
