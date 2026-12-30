// always @(x) waits for x to change; a body that reads what it writes must
// not retrigger itself (was compiled as combinational logic).
module t_anychg(input in);
  reg [7:0] hits = 8'h00;
  reg r;
  always @(in) hits = hits + 1;
  always @(r) hits = hits + 8'h10;
  initial begin #5 $display("anychg hits=%h", hits); $finish; end
endmodule
