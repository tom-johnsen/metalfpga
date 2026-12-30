module t_net_fc;
  integer f;
  initial #3 disable bl;
  initial begin f = 0;
  begin : bl fork #1 f = f + 1;
  begin #5 f = f + 10;
  end begin #4 f = f + 100;
  #4 f = f + 1000;
  end join f = 5;
  end f = f + 10000;
  end initial begin #19 $display("n %0d", f);
  end endmodule
