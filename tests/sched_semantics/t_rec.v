module t_rec;
  integer moves, r; reg [7:0] s;
  task automatic hanoi(input integer n, input integer a, input integer b, input integer c);
    begin if (n > 0) begin hanoi(n - 1, a, c, b); moves = moves + 1; hanoi(n - 1, c, b, a); end end
  endtask
  task automatic down(input integer n, output integer sum);
    integer part; begin #1; if (n == 0) sum = 0; else begin down(n - 1, part); sum = part + n; end end
  endtask
  function automatic integer gcd(input integer a, input integer b); gcd = b == 0 ? a : gcd(b, a % b); endfunction
  function automatic even(input integer n); even = n == 0 || odd(n - 1); endfunction
  function automatic odd(input integer n); odd = n != 0 && even(n - 1); endfunction
  function automatic integer ack(input integer m, input integer n);
    if (m == 0) ack = n + 1; else if (n == 0) ack = ack(m - 1, 1); else ack = ack(m - 1, ack(m, n - 1)); endfunction
  wire [31:0] w = gcd(s, 36);
  initial begin moves = 0; hanoi(5, 1, 2, 3); $display("r a %0d", moves); down(4, r); $display("r b %0d %0t", r, $time);
    $display("r c %0d %b %b", gcd(48, 18), even(7), odd(7)); $display("r d %0d", ack(2, 3)); s = 24; #1 $display("r e %0d", w); s = 27; #1 $display("r f %0d", w); end
endmodule
