module t_net_yc;
  function [7:0] c(input [7:0] v);
  reg [2:0] a;
  reg [3:0] b;
  begin {a, b} = {v[3:0], v[7:4]};
  c = {b, a};
  end endfunction initial begin $display("n %h", c(8'h5a));
  end endmodule
