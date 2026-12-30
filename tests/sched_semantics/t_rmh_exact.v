module t_rmh_exact;
  reg [31:0] rom [0:3];
  initial begin
    $readmemh("tests/sched_semantics/arr.hex", rom);
    #1 $display("rmh_exact rom1=%h", rom[1]);
    $finish;
  end
endmodule
