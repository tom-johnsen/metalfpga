module t_net_mg;
  reg [99:0] v;
  reg [70:0] w;
  initial begin v = 0;
  v <= #1 100'h123456789abcdef0123456789;
  w <= #2 v + 5;
  #1.5 $display("n %h", v);
  #1 $display("n %h", w);
  end endmodule
