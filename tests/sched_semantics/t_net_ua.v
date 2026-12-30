module t_net_ua;
  function real h(input b);
  begin h = 2.5;
  end endfunction function real g(input real v);
  g = v + 1;
  endfunction real m;
  parameter real P = h(1);
  initial begin m = h(0);
  $display("n %f %f %f", m, g(1.5), P);
  m = g(m) * 2;
  $display("n %f", m);
  end endmodule
