module t_init_noalways;
  reg rv;
  initial begin
    rv = 0;
  end
  initial begin
    #12 $display("noalways rv=%b", rv);
    $finish;
  end
endmodule
