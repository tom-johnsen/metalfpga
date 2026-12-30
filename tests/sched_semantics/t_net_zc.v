module t_net_zc;
  function [7:0] c(input [7:0] v);
  reg [3:0] a;
  reg [3:0] b;
  begin {a, b} = v;
  c = {b, a};
  end endfunction initial begin $display("n %h", c(8'h5a));
  end endmodule
