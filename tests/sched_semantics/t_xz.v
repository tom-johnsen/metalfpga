// modes: 4state
// x and z are two things: literals, storage, operators, displays, ===.
module t_xz;
  reg [7:0] a, b; reg [79:0] w; wire [3:0] open; wire [3:0] t; reg en; reg [3:0] d; tri1 up; reg [3:0] m [0:1]; reg [7:0] n;
  assign t = en ? d : 4'bz;
  initial begin
    a = 8'b10xz_zx01; b = 8'bzzzz_0000; w = {8'hzz, 64'h1, 8'hx5}; en = 0; d = 4'b1x0z;
    #1 $display("xz %b %h %b %h", a, a, b, b);
    $display("xz wide %h %b", w, w[79:68]);
    $display("xz open %b tri %b up %b", open, t, up);
    en = 1; #1 $display("xz drive %b", t);
    $display("xz eq %b %b %b %b", a === 8'b10xz_zx01, a === 8'b10xx_xx01, 1'bx === 1'bz, 1'bz !== 1'bx);
    $display("xz ops %b %b %b %b", a & 8'hff, a | 8'h00, ~a, a ^ 8'h00);
    $display("xz sum %b %b", b + 8'd1, b == 8'h0);
    $display("xz tern %b %b", 1'bx ? 4'b10z1 : 4'b11z0, 1'bz ? 2'b11 : 2'b11);
    $display("xz concat %b %b", {a[3:0], b[7:4]}, {3{a[4:3]}});
    $display("xz shift %b %b", a << 1, a >> 2);
    $display("xz bit %b %b %b", a[4], a[5], a[9]);
    casez (a[3:0]) 4'b?x01: $display("xz casez yes"); default: $display("xz casez no"); endcase
    casex (a) 8'b10110001: $display("xz casex yes"); default: $display("xz casex no"); endcase
    case (a[4]) 1'bx: $display("xz case x"); 1'bz: $display("xz case z"); default: $display("xz case none"); endcase
    m[0] = 4'bz01x; m[1] = m[0]; $display("xz array %b", m[1]);
    n <= 8'bz; #1 $display("xz nba %b", n); n = 8'bx; $display("xz x %b %h %d %0d", n, n, n, n); n = 8'bz; $display("xz z %b %h %d %0d", n, n, n, n);
    n = 8'b0000_00zz; $display("xz part %h %d", n, n); n = 8'b0000_00xz; $display("xz mix %h %d", n, n);
    $finish;
  end
endmodule
