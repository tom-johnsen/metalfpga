// modes: 4state
module t_net_io1;
  reg [3:0] a, b;
  reg e, f;
  wire [3:0] bus;
  wire [7:0] wide;
  assign bus = e ? a : 4'bz;
  pad p1 (bus, b, f);
  pad p2 ({wide[6:4], wide[0]}, b, 1'b1);
  wire [3:0] seen;
  pad p3 (.io(bus), .d(4'h0), .oe(1'b0), .q(seen));
  one o1 (wide[7]);
  initial begin a = 5;
  b = 10;
  e = 1;
  f = 0;
  #1 $display("n %b %b %b %b", bus, seen, p1.q, wide);
  e = 0;
  f = 1;
  #1 $display("n %b %b %b %b", bus, seen, p1.q, wide);
  f = 0;
  #1 $display("n %b %b %b", bus, seen, p1.q);
  end endmodule
module pad(inout [3:0] io, input [3:0] d, input oe, output [3:0] q);
  assign io = oe ? d : 4'bz;
  assign q = io;
  endmodule module one(inout x);
  assign x = 1;
  endmodule
