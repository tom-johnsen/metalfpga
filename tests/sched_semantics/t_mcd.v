module t_mcd; integer a, b, c, f, r; reg [8*20:1] s; reg [31:0] v; reg [71:0] w;
  initial begin
    a = $fopen("build/mcd_a.txt"); b = $fopen("build/mcd_b.txt"); $display("m a %h %h", a, b);
    $fdisplay(1, "m b terminal"); $fdisplay(1 | a, "m c both"); $fdisplay(a | b, "x %0d", 5); $fwrite(32'h8000_0001, "m d %s\n", "stdout");
    $fclose(a); c = $fopen("build/mcd_c.txt"); $display("m e %h", c); $fclose(b | c);
    f = $fopen("build/mcd_a.txt", "r"); $display("m f %h", f); r = $fgets(s, f); $display("m g %0d", r); r = $fscanf(f, "x %d", v); $display("m h %0d %0d", r, v); $fclose(f);
    r = $fopen("no/such/file", "r"); $display("m i %0d", r);
    f = $fopen("build/mcd_d.txt", "w"); $fwrite(f, "12:ab,3f zz-7 0b x%%y 101\n5 6"); $fclose(f); f = $fopen("build/mcd_d.txt", "r");
    r = $fscanf(f, "%d:%2s,%h %*s %b", v, s, w, c); $display("m j %0d %0d %0s %h", r, v, s, w); r = $fgetc(f); $display("m k %0d", r);
    $fclose(f); r = $sscanf("7 8,9", "%d %d,%d", a, b, c); $display("m l %0d %0d %0d %0d", r, a, b, c); r = $sscanf("abc", "%d", a); $display("m m %0d", r); r = $sscanf("", "%d", a); $display("m n %0d", r);
  end
endmodule
