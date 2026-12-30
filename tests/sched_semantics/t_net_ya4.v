module t_net_ya4;
  function real neg(input real x);
  neg = -x;
  endfunction function n(input real x);
  n = !x;
  endfunction localparam real P = neg(15.0);
  localparam N = n(0.0);
  localparam integer I = neg(2.5) * 2;
  initial begin $display("n %f %b %0d %f", P, N, I, neg(1.5));
  end endmodule
