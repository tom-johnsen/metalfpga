module t_net_na;
  reg clk;
  reg [3:0] state, state_next, state_val, state_xz, state_next_val, nb_state, nbb_state;
  reg [3:0] mem [0:3], mem_next [0:3];
  always @(posedge clk) begin state <= state_next;
  mem[1] <= mem_next[1];
  end always @* state_next = state + 1;
  initial begin state_val = 7;
  state_xz = 6;
  nb_state = 5;
  nbb_state = 4;
  state_next_val = 3;
  clk = 0;
  state = 1;
  mem_next[1] = 9;
  mem[1] = 0;
  #1 clk = 1;
  #1 $display("n %0d %0d %0d %0d %0d %0d %0d %0d", state, state_next, state_val, state_xz, state_next_val, nb_state, nbb_state, mem[1]);
  end endmodule
