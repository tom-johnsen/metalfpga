// A clockless pipeline (Sutherland's control) of gate C-elements; the ends
// answer after a while, the middle without any delay.
module cgate(input a, input b, input rst, output q);
  wire ab, aq, bq;
  and g1(ab, a, b);
  and g2(aq, a, q);
  and g3(bq, b, q);
  assign q = ~rst & (ab | aq | bq);
endmodule
module t_gate_pipe;
  reg rst, req, ack;
  wire c0, c1, c2, c3;
  integer n;
  cgate s0(req, ~c1, rst, c0);
  cgate s1(c0, ~c2, rst, c1);
  cgate s2(c1, ~c3, rst, c2);
  cgate s3(c2, ~ack, rst, c3);
  always @(c3) begin #3 ack = c3; end
  always @(c0) begin #1 if (!rst) req = ~c0; end
  always @(c3) if (!rst) begin
    n = n + 1;
    $display("pipe %0d token %0d out=%b", $time, n, c3);
  end
  initial begin
    rst = 1; req = 0; ack = 0; n = 0;
    #5 rst = 0;
    #1 req = 1;
    #59 $display("pipe tokens=%0d state=%b%b%b%b", n, c0, c1, c2, c3);
    $finish;
  end
endmodule
