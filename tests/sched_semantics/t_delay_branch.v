// Delayed assignments inside branches, with and without the scheduler VM.
module t_delay_branch;
  reg a, b, rst, clk;
  reg q, p, n;
  reg [7:0] v, w;
  integer i;
  always @(a or b or rst) if (rst) q <= #1 1'b0; else if (a == b) q <= #1 a;
  always @(a or b) begin p = #2 a ^ b; end
  always @(posedge clk) begin
    if (rst) begin v <= #3 8'h00; w = #1 8'hff; end
    else case (v[1:0])
      2'd0: v <= #3 v + 8'd1;
      2'd1: begin v <= #2 v + 8'd3; w = #1 v; end
      default: for (i = 0; i < 2; i = i + 1) v[i] <= #1 ~v[i];
    endcase
  end
  always @(negedge clk) if (!rst) n <= #4 ~n; else n <= #4 1'b0;
  always #5 clk = ~clk;
  initial begin
    clk = 0; rst = 1; a = 0; b = 0;
    #12 rst = 0; a = 1; #0 $display("branch %0t q=%b p=%b", $time, q, p);
    #4 $display("branch %0t q=%b p=%b v=%h w=%h n=%b", $time, q, p, v, w, n);
    b = 1; #1 $display("branch %0t q=%b p=%b", $time, q, p);
    #1 $display("branch %0t q=%b p=%b", $time, q, p);
    repeat (6) #9 $display("branch %0t q=%b p=%b v=%h w=%h n=%b", $time, q, p, v, w, n);
    $finish;
  end
endmodule
