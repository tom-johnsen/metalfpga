module t_rmh_short;
  reg [31:0] rom [0:15];
  initial begin
    $readmemh("tests/sched_semantics/arr.hex", rom);
    #1 $display("rmh_short rom1=%h", rom[1]);
    $finish;
  end
endmodule
