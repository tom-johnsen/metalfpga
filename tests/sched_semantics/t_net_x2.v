// modes: 4state
module t_net_x2;
  reg [63:0] p;
  reg [70:0] w;
  initial begin $display("n %b %b", p === 'hx, p !== 'bz);
  p = 'hx;
  w = 'bz;
  $display("n %h %h", p, w);
  p = 'hz5;
  $display("n %h", p);
  p = 32'hx;
  $display("n %h", p);
  w = 'h8;
  $display("n %h", w);
  end endmodule
