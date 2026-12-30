module t_net_fe;
  integer f;
  task t;
  begin : body fork #2 f = f + 1;
  #4 f = f + 10;
  join end endtask initial begin f = 0;
  fork t;
  #3 disable t;
  join #9 $display("n %0d %0d", f, $time);
  end endmodule
