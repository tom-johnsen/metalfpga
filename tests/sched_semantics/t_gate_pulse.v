// Pulses shorter than the delay vanish; $monitor speaks only when a value changes.
module t_gate_pulse; reg a; wire q, r; buf #(300, 900) g(q, a); assign #(900, 300) r = a;
initial begin a = 0; #2000 $monitor("pulse %0t a=%b q=%b r=%b", $time, a, q, r); #1000 a = 1; #100 a = 0; #100 a = 1; #1500 a = 0; #400 a = 1; #2000 a = 0; #200 a = 1; #50 a = 0; #3000 $finish; end endmodule
