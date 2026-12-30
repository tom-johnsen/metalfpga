module t_net_za;
  function [7:0] c(input [7:0] v);
  reg [2:0] a;
  reg [3:0] b;
  begin {a, b} = {v[3:0], v[7:4]};
  c = {b, a};
  end endfunction reg [7:0] r;
  initial begin r = 8'h5a;
  #1 $display("n %h", c(r));
  end endmodule
