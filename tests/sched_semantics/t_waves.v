// Writing a waveform file does not stop or change the simulation, and every
// wire has a place in it, also those that no process reads.
module t_waves;
  reg [3:0] a; reg b; wire c; wire [79:0] w; real r;
  assign c = ^a; assign w = {20{a}};
  initial begin
    $dumpfile("t_waves.vcd"); $dumpvars;
    #1 a = 4'h9; b = 0; r = 2.5; #1 b = c; $display("waves %h %b %h %f", a, b, w, r);
    repeat (5) #1 a = a + 1; #1 $display("waves %h %0d", w, $time); $finish;
  end
endmodule
