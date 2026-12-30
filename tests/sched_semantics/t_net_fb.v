module t_net_fb;
  integer f;
  initial begin f = 0;
  fork : bl #1 f = f + 1;
  #5 f = f + 10;
  #3 disable bl;
  join #9 $display("n %0d", f);
  end endmodule
