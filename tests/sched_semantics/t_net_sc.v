module t_net_sc;
  parameter pz = 8'sb10101010 >>> 3'sb110;
  parameter pa = 8'sb10101010 >> 6;
  localparam pb = 4'sb1000 + 4'sb0001;
  localparam pc = -4'sd3;
  initial begin $display("n %b %b %0d %0d", pz, pa, pb, pc);
  if (pz !== 8'b11111110) $display("n ne");
  if (pz == -2) $display("n m2");
  $display("n %h", {pz, pa});
  end endmodule
