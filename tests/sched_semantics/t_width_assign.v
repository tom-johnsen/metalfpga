// The target of an assignment widens the arithmetic on its right.
module t_width_assign;
  reg [7:0] a, b; reg signed [7:0] x, z; reg [8:0] s; reg c; reg [7:0] t; reg [15:0] w; reg signed [15:0] sw;
  wire [8:0] ws; wire wc; wire [7:0] wt; wire [15:0] wm; reg [7:0] i;
  function [15:0] mul(input [7:0] p, input [7:0] q); mul = p * q; endfunction
  function signed [15:0] sadd(input signed [7:0] p, input signed [7:0] q); sadd = p + q - 8'sd1; endfunction
  task put(input [15:0] v); $display("assign task %h", v); endtask
  assign ws = a + b;
  assign {wc, wt} = a + b;
  assign wm = a * b;
  initial begin
    a = 8'hf0; b = 8'h20; x = -8'sd100; z = -8'sd100; #1;
    s = a + b; {c, t} = a + b; w = a * b; sw = x + z;
    $display("assign s=%h c=%b t=%h w=%h sw=%0d", s, c, t, w, sw);
    $display("assign ws=%h wc=%b wt=%h wm=%h", ws, wc, wt, wm);
    w = (a + b) >> 1; $display("assign shr %h", w);
    w = (a + b) + 16'd1; $display("assign nest %h", w);
    w = {a + b, 8'h00}; $display("assign concat %h", w);
    w = -a; $display("assign neg %h", w); w = ~a; $display("assign not %h", w);
    w = c ? a + b : 8'd0; $display("assign tern %h", w);
    sw = x * z; $display("assign smul %0d", sw); sw = x + b; $display("assign mixed %0d", sw);
    sw = x >>> 1; $display("assign sar %0d", sw); sw = (x + z) / 8'sd3; $display("assign sdiv %0d", sw);
    w = mul(a, b); $display("assign func %h %0d", w, sadd(x, z));
    put(a + b);
    s <= a + b; #1 $display("assign nba %h", s);
    w = 0; for (i = 0; i + 8'd128 < 9'd260; i = i + 8'd50) w = w + 1; $display("assign loop %0d i=%0d", w, i);
    w = a << 4; $display("assign shl %h", w); w = (a << 4) | b; $display("assign shlor %h", w);
    $display("assign avg %h", (a + b + 0) >> 1);
    $display("assign self %h", a + b);
    $finish;
  end
endmodule
