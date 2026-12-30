module t_list_f08;
  integer i;
  reg signed [70:0] w;
  reg [70:0] u;
  initial begin i = -1;
  w = -1;
  u = 3;
  $display("n %0d %0d %0d %0d", (-1) ** -1, 1 ** -1, i ** 3, 2 ** -1);
  $display("n %0d %0d %0d", w ** 3, w ** 2, u ** 40);
  $display("n %0d", 5 ** 3 ** 2);
  end endmodule
