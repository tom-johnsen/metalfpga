module t_net_fa;
  integer f;
  initial begin f = 0;
  begin : bl fork #1 f = f + 1;
  #5 f = f + 10;
  #3 disable bl;
  join f = 100;
  end #9 $display("n %0d", f);
  end endmodule
