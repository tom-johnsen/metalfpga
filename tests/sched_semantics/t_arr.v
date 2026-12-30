module t_arr;
  reg clk = 0;
  always #5 clk = ~clk;
  reg [31:0] mem [0:15];
  reg [31:0] rom [0:15];
  reg we = 0;
  initial begin
    mem[3] = 32'h00001234;
    $readmemh("tests/sched_semantics/arr.hex", rom);
  end
  always @(posedge clk) begin
    if (we) mem[2] <= 32'hdeadbeef;
    if (we) rom[0] <= 32'h0;
  end
  initial begin
    #1 $display("t1 mem3=%h rom1=%h", mem[3], rom[1]);
    #11 $display("t12 mem3=%h rom1=%h", mem[3], rom[1]);
    $finish;
  end
endmodule
