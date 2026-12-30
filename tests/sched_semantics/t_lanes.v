module t_lanes;
  reg clk = 0;
  always #5 clk = ~clk;
  reg [31:0] m [0:3];
  reg [15:0] s = 16'h1234;
  initial m[1] = 32'h11223344;
  always @(posedge clk) begin
    m[1][7:0] <= 8'hAA;
    m[1][31:24] <= 8'hBB;
    s[3:0] <= 4'hF;
  end
  initial begin
    #7 $display("lanes m1=%h s=%h", m[1], s);
    $finish;
  end
endmodule
