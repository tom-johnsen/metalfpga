// More service records in one step than the default ring capacity (32):
// the scheduler must apply back-pressure instead of killing the process.
module t_svc_burst;
  integer i;
  initial begin
    for (i = 0; i < 80; i = i + 1)
      $display("svc_burst %0d", i);
    $finish;
  end
endmodule
