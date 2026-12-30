module t_net_fg;
  integer f;
  task t;
  fork : fk #2 f = f + 1;
  #4 f = f + 10;
  #3 disable fk;
  join endtask initial begin f = 0;
  t;
  $display("n %0d %0d", f, $time);
  #9 $display("n %0d %0d", f, $time);
  end endmodule
