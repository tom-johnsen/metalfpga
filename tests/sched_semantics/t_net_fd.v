module t_net_fd;
  integer f, k;
  initial begin f = 0;
  for (k = 0;
  k < 3;
  k = k + 1) begin : b1 fork : b2 #1 f = f + 1;
  #(k + 1) if (k == 1) disable b2;
  #5 f = f + 10;
  join f = f + 100;
  end #1 $display("n %0d %0d", f, $time);
  end endmodule
