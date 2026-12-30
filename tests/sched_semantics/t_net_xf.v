module t_net_xf;
  reg [64:0] u;
  reg signed [64:0] i;
  real r;
  initial begin r = 2.0**64;
  u = r;
  $display("n %0d", u);
  r = -(2.0**63);
  i = r;
  $display("n %0d", i);
  r = 1.0e10;
  u = r;
  $display("n %0d", u);
  u = 65'h1_00000000_00000001;
  r = u;
  $display("n %0f", r);
  end endmodule
