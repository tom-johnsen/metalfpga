// %m names the instance that speaks.
module t_scope_name;
  leaf a(); mid b();
  initial begin #2 $display("scope %m 100%%m"); $finish; end
endmodule
module mid; leaf c(); initial #1 $display("scope %m at %0d", $time); endmodule
module leaf; initial $display("scope %m"); endmodule
