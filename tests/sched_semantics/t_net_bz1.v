// modes: 4state
module t_net_bz1;
  reg z;
  wire a, b, c, d;
  bufif1 (a, z, 1'b1);
  buf (b, z);
  bufif0 (c, z, 1'b1);
  nmos (d, z, 1'b1);
  initial begin z = 1'bz;
  #1 $display("n %b %b %b %b", a, b, c, d);
  end endmodule
