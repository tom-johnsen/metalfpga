module t_net_ug;
  reg [15:0] s;
  initial begin $display("n |%d|%b|%h|", "A", "AB", "ABC");
  s = "hi";
  $display("n |%s|%0d|%s|", s, s, 24'h414243);
  $display("n %c%c", "A", 8'h42);
  end endmodule
