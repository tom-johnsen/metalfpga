module t_net_va;
  reg a, c;
  initial begin c = 0;
  fork begin @* a = c;
  $display("n zwei %0t %b", $time, a);
  end #5 c = 1;
  join $display("n end");
  end endmodule
