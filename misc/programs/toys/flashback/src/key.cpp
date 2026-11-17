
#include		"flashback.hpp"

extern "C"
t_bunny_response	flashback_loop(Flashback		&fb);

// Clamp the target before changing the clock: a rewind is observable by
// Frames even if the clock is moved forward again before their next access.
static hbs::Tick		past_tick(const Flashback	&fb,
				  hbs::Tick		amount)
{
  const hbs::Tick now = fb.wclock;
  const hbs::Tick target = now > amount ? now - amount : 0;
  return target < fb.oldest ? fb.oldest : target;
}

extern "C"
t_bunny_response	flashback_key(t_bunny_event_state	state,
				      t_bunny_keysym		sym,
				      Flashback			&fb)
{
  if (state == GO_DOWN)
    return (GO_ON);
  if (sym == BKS_F1)
    fb.wclock = past_tick(fb, 10);
  if (sym == BKS_F2)
    fb.wclock = past_tick(fb, 20);
  if (sym == BKS_F3)
    fb.wclock = past_tick(fb, 40);
  if (sym == BKS_F4)
    fb.wclock = past_tick(fb, 80);

  if (sym >= BKS_F5 && sym <= BKS_F8)
    {
      hbs::Tick now = fb.wclock;

      if (sym == BKS_F5)
	fb.wclock = past_tick(fb, 20);
      if (sym == BKS_F6)
	fb.wclock = past_tick(fb, 40);
      if (sym == BKS_F7)
	fb.wclock = past_tick(fb, 80);
      if (sym == BKS_F8)
	fb.wclock = fb.oldest;

      if (fb.bouncers.size())
	fb.bouncers.clear();
      else
	{
	  fb.bouncers.emplace_back(fb.wclock, std::cerr, fb, RED, 0);
	  fb.bouncers.emplace_back(fb.wclock, std::cerr, fb, GREEN, 1);
	  fb.bouncers.emplace_back(fb.wclock, std::cerr, fb, BLUE, 2);
	}

      while (fb.wclock != now)
	flashback_loop(fb);
    }



  if (sym == BKS_F12) // Provoquer un ExcessiveLag
    fb.wclock = 0;
  return (GO_ON);
}

