module t_list_f13;
  reg [99:0] s;
  reg [7:0] a;
  reg [70:0] w;
  initial begin s = {1'b1, 64'b0};
  a = 8'h81;
  w = 71'h5;
  $display("n %0d %h %h", 1 >> {1'b1, 64'b0}, a << s, w << s);
  s = 3;
  $display("n %h %h %h", a >> s, w << s, $signed(a) >>> s);
  s = 200;
  $display("n %h %h", a << s, $signed(a) >>> s);
  end endmodule
