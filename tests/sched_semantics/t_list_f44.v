module t_list_f44;
  integer q;
  task t(input [3:0] a, output [7:0] y);
  reg [7:0] m [0:3];
  integer i;
  begin y = m[a[1:0]];
  for (i = 0;
  i < 4;
  i = i + 1) m[i] = a + i;
  y = m[2];
  end endtask reg [7:0] r;
  initial begin t(3, r);
  $display("n %0d", r);
  t(9, r);
  $display("n %0d", r);
  end endmodule
