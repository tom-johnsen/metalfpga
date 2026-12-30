// A system function inside a larger expression (was: simulation abort).
module t_syscall_expr;
  reg v;
  reg w;
  initial begin
    v = $test$plusargs("no_such_plusarg") || 1;
    w = $test$plusargs("no_such_plusarg") && 1;
    #1 $display("syscall_expr v=%b w=%b", v, w);
    $finish;
  end
endmodule
