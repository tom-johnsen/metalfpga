// modes: 4state
primitive maj(output o, input a, input b, input c); table 0 0 ? : 0; 0 ? 0 : 0; ? 0 0 : 0; 1 1 ? : 1; 1 ? 1 : 1; ? 1 1 : 1; endtable endprimitive
primitive latch(q, g, d); output q; reg q; input g, d; initial q = 1'b0; table 1 0 : ? : 0; 1 1 : ? : 1; 0 ? : ? : -; endtable endprimitive
primitive dffr(q, c, d, r); output q; reg q; input c, d, r;
 table // c d r : q : q+
  (01) 0 0 : ? : 0; (01) 1 0 : ? : 1; (0x) 1 0 : 1 : 1; (0x) 0 0 : 0 : 0; (?0) ? 0 : ? : -; ? * 0 : ? : -; ? ? 1 : ? : 0; ? b (10) : ? : -; endtable endprimitive
primitive jk(q, c, j, k); output q; reg q; input c, j, k;
 table f 0 0 : ? : -; f 0 1 : ? : 0; f 1 0 : ? : 1; f 1 1 : 0 : 1; f 1 1 : 1 : 0; r ? ? : ? : -; b * ? : ? : -; b ? * : ? : -; p ? ? : ? : -; endtable endprimitive
module t_udp; reg a, b, c, g, d, r, j, k; wire m, l, q, t; maj (m, a, b, c); latch (l, g, d); dffr f(q, c, d, r); jk h(t, c, j, k); integer i; reg [7:0] s;
 initial begin s = 8'h5b; a = 0; b = 1; g = 0; {c, d, r, j, k} = 0; #1 $display("u a %b %b %b %b", m, l, q, t);
  for (i = 0; i < 40; i = i + 1) begin s = {s[6:0], s[7] ^ s[5] ^ s[4] ^ s[3]}; #1; case (s[2:0]) 0: a = s[4]; 1: b = s[5] ? 1'bx : s[3]; 2: c = ~c; 3: d = s[6]; 4: g = ~g; 5: r = s[3] & s[4]; 6: j = s[5]; 7: begin k = s[4]; c = ~c; end endcase #1 $display("u b%0d %b %b %b %b", i, m, l, q, t); end
  c = 1'bx; #1 $display("u c %b %b %b %b", m, l, q, t); end endmodule
