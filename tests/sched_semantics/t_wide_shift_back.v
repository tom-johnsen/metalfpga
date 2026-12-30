// The low byte of a wide value shifted right and back: the Metal compiler once
// made 0 of it.
module t_wide_shift_back;
  reg signed [7:0] s;
  reg [129:0] c;
  reg [127:0] a, b;
  wire [7:0] low, plain;
  wire [127:0] all;
  assign low = (((c ? a : b[74:30]) >> s) << s);
  assign plain = (((c ? a : b) >> s) << s);
  assign all = (((c ? a : b[74:30]) >> s) << s);
  initial begin
    s = 8'h6; c = 130'h200000000000000000000000000000000; b = 128'h80000000000000000000000000000000; a = 128'h3fdf3a521595d552dcdddf87c0f35c7;
    #1 $display("back %h %h %h", low, plain, all);
    $finish;
  end
endmodule
