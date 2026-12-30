module t_net_fk1;
  integer n;
  initial begin n = 0;
  fork : f #5 n = n + 1;
  #10 disable f;
  #20 n = n + 100;
  begin #1 n = n + 10;
  end join $display("n %0d %0t", n, $time);
  end endmodule
