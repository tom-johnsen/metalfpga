module t_net_mi;
  wire [3:0] w;
  reg [3:0] d;
  buf b [3:0] (w, d);
  reg [3:0] c;
  initial begin d = 5;
  #1 force w = 4'b1010;
  $display("n %b %b", w, w[2:1]);
  c = w + 1;
  $display("n %0d", c);
  release w;
  $display("n %b", w);
  #1 $display("n %b", w);
  end endmodule
