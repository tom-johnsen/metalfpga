// modes: 4state
module t_rawbits; integer f, r; reg [31:0] a, b; reg [70:0] w, v; reg [7:0] c, d;
  initial begin a = 32'h12x4_5z78; w = {7'b1x0z101, 64'hfedc_ba98_7654_3210}; c = 8'hz3;
    f = $fopen("build/raw.bin", "wb"); $fwrite(f, "%u%z%u%z%z", a, a, w, w, c); $fclose(f); f = $fopen("build/raw.bin", "rb");
    r = $fscanf(f, "%u", b); $display("q a %0d %h", r, b); r = $fscanf(f, "%z", b); $display("q b %0d %h", r, b); r = $fscanf(f, "%u%z", v, w); $display("q c %0d %h %h", r, v, w); r = $fscanf(f, "%z", d); $display("q d %0d %h", r, d); r = $fscanf(f, "%u", b); $display("q e %0d", r); end endmodule
