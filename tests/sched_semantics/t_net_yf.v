module t_net_yf;
  reg [3:0] idx;
  reg [7:0] pid;
  reg [7:0] count, params, sched_pc;
  initial begin idx = 3;
  pid = 4;
  count = 5;
  params = 6;
  sched_pc = 7;
  #1 $display("n %0d %0d %0d %0d %0d", idx, pid, count, params, sched_pc);
  end endmodule
