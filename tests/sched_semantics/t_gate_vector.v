// C-elements whose outputs are single bits of one vector.
module t_gate_vector;
  parameter W = 64;
  reg [7:0] a, b;
  reg [W-1:0] x, y;
  reg rst;
  wire [7:0] q;
  wire [W-1:0] w;
  wire [9:0] part;
  genvar i;
  generate
    for (i = 0; i < 8; i = i + 1) begin : n
      assign q[i] = ~rst & ((a[i] & b[i]) | (q[i] & (a[i] | b[i])));
    end
    for (i = 0; i < W; i = i + 1) begin : m
      assign w[i] = ~rst & ((x[i] & y[i]) | (w[i] & (x[i] | y[i])));
    end
  endgenerate
  // Bits 3:0 hold, bits 9:4 are plain logic of them.
  assign part[3:0] = rst ? 4'd0 : (a[0] ? b[3:0] : part[3:0]);
  assign part[9:4] = {2'b10, ~part[3:0]};
  initial begin
    rst = 1; a = 0; b = 0; x = 0; y = 0;
    #5 rst = 0; a = 8'hf5; b = 8'h3b; x = {W{1'b1}}; y = {16{4'h6}};
    #5 $display("vector one   q=%h w=%h part=%b", q, w, part);
    a = 8'h30; b = 8'h0f; x = {16{4'h2}}; y = {16{4'h5}};
    #5 $display("vector two   q=%h w=%h part=%b", q, w, part);
    a = 8'h00; b = 8'h20; y = 0;
    #5 $display("vector three q=%h w=%h part=%b", q, w, part);
    x = 0; b = 0;
    #5 $display("vector four  q=%h w=%h part=%b", q, w, part);
    $finish;
  end
endmodule
