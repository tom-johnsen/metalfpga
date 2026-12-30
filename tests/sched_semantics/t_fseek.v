module t_fseek; integer f, r, n; reg [79:0] s; reg [7:0] c;
  initial begin f = $fopen("build/t_k.txt", "w"); $fdisplay(f, "a1"); $fdisplay(f, "b2"); $fclose(f); f = $fopen("build/t_k.txt", "r"); n = 0;
    r = $fgets(s, f); while (!$feof(f)) begin n = n + 1; $display("k %0d %0s", $ftell(f), s[79:8]); r = $fgets(s, f); end $display("k n %0d", n);
    r = $rewind(f); r = $fgets(s, f); $display("k r %0d %0s", r, s[79:8]); r = $fseek(f, -3, 2); r = $fgets(s, f); $display("k s %0s %0d", s[79:8], $ftell(f));
    r = $fseek(f, 1, 0); c = $fgetc(f); $display("k c %s", c); r = $ungetc(c, f); c = $fgetc(f); $display("k u %s", c); $fclose(f); end
endmodule
