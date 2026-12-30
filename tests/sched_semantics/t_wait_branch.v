// Waiting of every kind inside branches and loops, nested, with labels.
module t_wait_branch;
  reg clk, go; reg [7:0] n, m; integer i, j, k; reg [3:0] sel; event ev;
  always #5 clk = ~clk;
  task slow(input [7:0] by); begin #2 m = m + by; end endtask
  always @(posedge clk) begin
    if (n[0]) begin
      #1 $display("wait odd %0t n=%0d", $time, n);
      if (n[1]) #1 m = m + 8'd1; else begin @(negedge clk) m = m + 8'd2; end
    end else if (n[2]) begin : inner
      if (m > 8'd20) disable inner;
      #3 m = m + 8'd3;
    end
    n = n + 8'd1;
  end
  initial begin
    clk = 0; n = 0; m = 0; go = 0; sel = 0;
    for (i = 0; i < 3; i = i + 1) begin
      #4 $display("wait for %0t i=%0d", $time, i);
      for (j = 0; j < i; j = j + 1) #1 k = j;
    end
    while (n < 8'd6) begin
      @(negedge clk) #1;
      case (n[3:0])
        4'b0001, 4'b0011: #1 $display("wait case %0t n=%0d m=%0d", $time, n, m);
        4'b0100, 4'b0010: begin repeat (2) @(negedge clk); sel = sel + 4'd1; end
        default: sel = sel + 4'd2;
      endcase
    end
    if (sel > 0) wait (clk == 1'b0) $display("wait level %0t sel=%0d", $time, sel);
    if (go) #100 $display("wait never"); else if (!go) fork #3 k = 7; #6 k = k + 1; join
    $display("wait fork %0t k=%0d", $time, k);
    if (k == 8) begin #1 -> ev; end
    #41 $display("wait end %0t n=%0d m=%0d sel=%0d", $time, n, m, sel);
    $finish;
  end
  always @(ev) if (k == 8) begin #2 $display("wait event %0t", $time); end
endmodule
