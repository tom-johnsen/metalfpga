module t_loopvar;
  reg [7:0] i, w; integer j;
  initial begin
    #1 w = 0; for (i = 0; i < 8'd150; i = i + 8'd50) w = w + 1;
    $display("loop w=%0d i=%0d", w, i);
    for (j = 0; j < 4; j = j + 1) w = w + 1;
    $display("loop w=%0d j=%0d", w, j);
    $finish;
  end
endmodule
