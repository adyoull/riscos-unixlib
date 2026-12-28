/* Copyright (c) 2026 Andrew Youll.  */
struct fake {
  int modules, open, opens, closes, paused, stall, rate, blocksize, sm_limit, blocks, yields, ints_toggles;
  int fatal_yields, clock_plays;   /* yields with the hold taken; clock() plays */
  unsigned volume; char name[64]; char *env_dsp;
  char var_owner[16]; int var_set;   /* UnixLib$DSPOwner */
  long long now_us, first_unpause_us, underruns_us;
  int added, played, max_queued; double frac;
  unsigned char *out; int out_len, out_cap;
};
extern struct fake F;
extern int fake_pid;
extern int dr_state, dr_nbuf, dr_activations, dr_deactivations, dr_numbuf_calls, dr_streamed, dr_waiting;
void fake_reset (void);
int fake_yield (void);
