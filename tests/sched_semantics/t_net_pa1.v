// modes: 4state
module t_net_pa1;
  reg [3:0] a;
  reg e;
  wire [3:0] w;
  wire [3:0] v;
  wire [0:3] u;
  wire p, q;
  pullup up[3:0] (w);
  pulldown (v[2]), (v[0]);
  assign w = e ? a : 4'bz;
  assign v[3] = a[0];
  tran t[3:0] (w, u);
  tranif1 t1 (v[1], p, e), t2 (p, q, a[0]);
  initial begin e = 0;
  a = 5;
  #1 $display("n %b %b %b %b %b", w, v, u, p, q);
  e = 1;
  #1 $display("n %b %b %b %b %b", w, v, u, p, q);
  end endmodule
