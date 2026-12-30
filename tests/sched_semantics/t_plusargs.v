// $test$plusargs/$value$plusargs standalone, inside expressions and in a
// compound if condition (hoisted into temporaries during elaboration).
module t_plusargs;
  reg a, b, c;
  integer n;
  initial begin
    a = $test$plusargs("foo");
    b = $test$plusargs("foo") && 1;
    c = !$test$plusargs("foo") || 0;
    n = 0;
    if ($value$plusargs("n=%d", n) && n > 2) n = n + 100;
    #1 $display("t_plusargs a=%b b=%b c=%b n=%0d", a, b, c, n);
    $finish;
  end
endmodule
