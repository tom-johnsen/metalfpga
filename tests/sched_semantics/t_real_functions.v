// Every real function once; they call each other several levels deep.
module t_real_functions;
  real x, y;
  initial begin
    x = 0.7; y = 2.3;
    $display("rfun %f %f %f %f", $ln(y), $log10(y), $exp(x), $sqrt(y));
    $display("rfun %f %f %f %f", $pow(y, x), $floor(-y), $ceil(-y), $hypot(x, y));
    $display("rfun %f %f %f", $sin(x), $cos(x), $tan(x));
    $display("rfun %f %f %f %f", $asin(x), $acos(x), $atan(x), $atan2(x, -y));
    $display("rfun %f %f %f", $sinh(x), $cosh(x), $tanh(x));
    $display("rfun %f %f %f", $asinh(x), $acosh(y), $atanh(x));
    $display("rfun %f %f", x ** 3, $sqrt($exp($sin($pow(x, y)))));
    $finish;
  end
endmodule
