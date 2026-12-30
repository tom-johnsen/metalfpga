module t_rmh_late;
  reg [31:0] rom [0:3];
  initial begin
    $readmemh("tests/sched_semantics/arr.hex", rom);
    #1 $display("rmh_late t1 rom1=%h", rom[1]);
    #99 $display("rmh_late t100 rom1=%h", rom[1]);
    $finish;
  end
endmodule
