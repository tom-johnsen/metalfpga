module t_net_mb;
  reg [99:0] v;
  reg [6:0] k;
  initial begin v = 0;
  k = 70;
  v[k +: 8] <= #1 8'hab;
  v[k] <= #2 0;
  v[7:0] <= #2 8'hcd;
  #1.5 $display("n %h", v);
  #1 $display("n %h", v);
  end endmodule
