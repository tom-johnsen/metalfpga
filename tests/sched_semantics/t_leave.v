module sub(input c, output reg [3:0] n); initial n = 0; always @(posedge c) begin : b if (n == 2) disable b; n = n + 1; end endmodule
module t_leave;
  integer i, j, n, k; reg c; wire [3:0] p, q; reg [7:0] v; reg [3:0] first;
  sub s1(c, p), s2(~c, q);
  always @* begin : find
    first = 15;
    for (i = 0; i < 8; i = i + 1) if (v[i]) begin first = i; disable find; end
  end
  task t(input [3:0] a, output [3:0] y); begin y = 1; if (a > 3) disable t; y = 2; end endtask
  reg [3:0] y1, y2;
  initial begin
    n = 0; k = 0; c = 0; v = 8'h30;
    begin : outer
      for (j = 0; j < 10; j = j + 1) begin : inner
        if (j == 2) disable inner;
        if (j == 5) disable outer;
        n = n + j;
      end
      n = 1000;
    end
    $display("l a %0d %0d", n, j);
    begin : out forever begin k = k + 1; if (k > 7) disable out; #1; end end
    $display("l b %0d %0t", k, $time);
    repeat (5) begin : one c = ~c; #1; if (c) disable one; k = k + 1; end
    $display("l c %0d %0d %0d %0d", k, p, q, first);
    v = 0; #1 $display("l d %0d %0d", first, i);
    t(2, y1); t(9, y2); $display("l e %0d %0d", y1, y2);
  end
endmodule
