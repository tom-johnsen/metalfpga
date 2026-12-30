// $monitor speaks at the end of the time step, once, with the final values.
module t_monitor_end;
  reg [3:0] a, b; wire [3:0] c; integer i;
  assign c = a + b;
  initial begin
    a = 0; b = 0;
    #5 $monitor("mon %0t a=%h b=%h c=%h", $time, a, b, c); $display("plain first");
    a = 1; b = 2;
    #1 a = 3; #0 a = 4; b <= 5; $display("plain %0t", $time);
    #1 for (i = 0; i < 4; i = i + 1) a = a + 1;
    #1 a = 9;
    #1 $monitoroff; a = 1; #1 a = 2; $monitoron; #1 a = 3;
    #1 $monitor("two %0t a=%h", $time, a); #1 b = 0; #1 a = 0;
    #1 $strobe("strobe %0t a=%h", $time, a); a = 7;
    #1 $finish;
  end
endmodule
