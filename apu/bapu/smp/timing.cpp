template<unsigned cycle_frequency>
void SMP::Timer<cycle_frequency>::tick() {
  if(++stage1_ticks < cycle_frequency) return;

  stage1_ticks = 0;
  if(enable == false) return;

  if(++stage2_ticks != target) return;

  stage2_ticks = 0;
  stage3_ticks = (stage3_ticks + 1) & 15;
}

template<unsigned cycle_frequency>
void SMP::Timer<cycle_frequency>::tick(unsigned clocks) {
  stage1_ticks += clocks;
  if(stage1_ticks < cycle_frequency) return;

  stage1_ticks -= cycle_frequency;
  if(enable == false) return;

  if(++stage2_ticks != target) return;

  stage2_ticks = 0;
  stage3_ticks = (stage3_ticks + 1) & 15;
}

// The same as calling tick() 'clocks' times.
template<unsigned cycle_frequency>
void SMP::Timer<cycle_frequency>::advance(unsigned clocks) {
  clocks += stage1_ticks;
  stage1_ticks = clocks % cycle_frequency;
  unsigned periods = clocks / cycle_frequency;
  if(periods == 0 || enable == false) return;

  const unsigned first = ((target - stage2_ticks - 1) & 255) + 1;  // periods until stage 2 next meets the target
  if(periods < first) { stage2_ticks += periods; return; }
  periods -= first;
  const unsigned lap = ((target - 1) & 255) + 1;                   // a target of 0 is 256
  stage3_ticks = (stage3_ticks + 1 + periods / lap) & 15;
  stage2_ticks = periods % lap;
}

void SMP::sync_timers() {
  const unsigned clocks = timer_clocks;
  if(clocks == 0) return;
  timer_clocks = 0;
  timer0.advance(clocks);
  timer1.advance(clocks);
  timer2.advance(clocks);
}
