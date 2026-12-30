// modes: 4state
primitive mux(o, s, a, b); output o; input s, a, b; table 0 1 ? : 1; 0 0 ? : 0; 1 ? 1 : 1; 1 ? 0 : 0; endtable endprimitive
primitive dff(q, c, d); output q; reg q; input c, d; table r 0 : ? : 0; r 1 : ? : 1; f ? : ? : -; ? * : ? : -; endtable endprimitive
module t_prim; reg s, a, b, c, d; wire o, q; mux m(o, s, a, b); dff f(q, c, d); initial begin s = 0; a = 1; b = 0; c = 0; d = 1; #1 $display("u a %b", o); s = 1; #1 $display("u b %b", o); c = 1; #1 $display("u c %b", q); d = 0; #1 $display("u d %b", q); c = 0; #1 c = 1; #1 $display("u e %b", q); end endmodule
