// Drivers that let go, with a delay for it.
// modes: 4state
module t_tri_delay;
  reg a, en, b, eb; wire y, bus; wire [3:0] z; reg [3:0] d;
  bufif1 #(2, 4, 6) g1(y, a, en);
  assign #3 bus = en ? a : 1'bz; assign #5 bus = eb ? b : 1'bz;
  assign #(2, 4, 8) z = en ? d : 4'bz;
  initial begin a = 1; en = 1; b = 0; eb = 0; d = 4'h9;
    #21 $display("tri y=%b bus=%b z=%b", y === 1'b1, bus, z);
    en = 0; eb = 1; #4 $display("tri still=%b bus known=%b z=%b", y === 1'b1, (^bus) !== 1'bx, z); #6 $display("tri off=%b bus=%b", (^y) === 1'bx, bus);
    en = 1; a = 0; eb = 0; #10 $display("tri y=%b bus=%b z=%b", y, bus, z); $finish; end
endmodule
