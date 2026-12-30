module t_abort;
  integer n, m; reg go;
  initial begin n = 0; begin : work forever begin #2 n = n + 1; end end $display("a a %0d %0t", n, $time); #20 n = 100; end
  initial begin go = 0; m = 0; #9 disable work; #1 disable work; #1 disable work; end
  task slow(input integer d); begin #d; m = m + 1; #d; m = m + 10; end endtask
  initial begin slow(3); $display("a b %0d %0t", m, $time); slow(4); $display("a c %0d %0t", m, $time); end
  initial begin #11 disable slow; #30 $display("a d %0d %0d", n, m); end
endmodule
