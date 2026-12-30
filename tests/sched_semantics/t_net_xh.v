module t_net_xh;
  function [7:0] c(input [7:0] v);
  reg [2:0] a;
  reg [3:0] b;
  begin {a, b} = {v[3:0], v[7:4]};
  {c[3:0], c[7:4]} = {b, a};
  end endfunction localparam P = c(8'h5a);
  initial begin $display("n %h %h", P, c(8'h5a));
  end endmodule
