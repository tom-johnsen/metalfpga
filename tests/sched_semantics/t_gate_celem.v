// A Muller C-element made of gates: the output feeds back and has to hold.
module celem(input a, input b, input rst, output q);
  assign q = ~rst & ((a & b) | (q & (a | b)));
endmodule
module t_gate_celem;
  reg a, b, rst;
  wire q;
  integer i;
  reg [15:0] seq;
  celem u(a, b, rst, q);
  initial begin
    rst = 1; a = 0; b = 0; seq = 16'b00_01_11_10_00_10_11_01;
    #5 rst = 0;
    for (i = 0; i < 8; i = i + 1) begin
      {a, b} = seq[15:14]; seq = {seq[13:0], 2'b00};
      #5 $display("celem a=%b b=%b q=%b", a, b, q);
    end
    a = 1; b = 1; #5 a = 0; #50 $display("celem held q=%b", q);
    rst = 1; #1 $display("celem reset q=%b", q);
    $finish;
  end
endmodule
