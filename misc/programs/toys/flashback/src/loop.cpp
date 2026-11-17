
#include		"flashback.hpp"
#include		<cstdlib>
#include		<utility>

static void		collide_batches(Flashback		&fb,
					const FlashbackState	&state)
{
  constexpr int		contact_distance = 4;

  for (size_t i = 0; i < fb.balls.size(); ++i)
    {
      if (!state.BallPresent(i))
        continue;
      BallBase		&first = fb.balls[i];
      const size_t	next_batch =
	(i / FlashbackState::BatchSize + 1) * FlashbackState::BatchSize;

      for (size_t j = next_batch; j < fb.balls.size(); ++j)
        {
          if (!state.BallPresent(j))
            continue;
          const BallBase	&second = std::as_const(fb.balls[j]);
          const auto		dx = first.position.x - second.position.x;
          const auto		dy = first.position.y - second.position.y;

          if (std::abs(dx) > contact_distance || std::abs(dy) > contact_distance ||
              dx * dx + dy * dy > contact_distance * contact_distance)
            continue;

          const auto		approach = dx * (first.speed.x - second.speed.x) +
            dy * (first.speed.y - second.speed.y);

          if (approach < 0)
            std::swap(first.speed, fb.balls[j].Now()->speed);
        }
    }
}

extern "C"
t_bunny_response	flashback_loop(Flashback	&fb)
{
  hbs::Tick		oldest = -1;  
  size_t		i;
  size_t		j;
  const auto		*network = fb.network_state ? fb.network_state->Now() : nullptr;

  for (i = 0; i < fb.balls.size(); ++i)
    {
      if (network && !network->BallPresent(i))
        continue;
      BallBase		&ball = fb.balls[i];

      auto tmp = fb.balls[i].OldestTick();
      if (tmp < oldest)
	oldest = tmp;
      ball.position += ball.speed;
      if (ball.position.x < 0 || ball.position.x >= fb.window->buffer.width)
	ball.speed.x *= -1;
      if (ball.position.y < 0 || ball.position.y >= fb.window->buffer.height)
	ball.speed.y *= -1;

      for (j = 0; j < fb.bouncers.size(); ++j)
	{
          if (network && !((network->mask >> j) & 1))
            continue;
	  const BouncerBase &bouncer = std::as_const(fb.bouncers[j]);
	  
	  if (ball.position.x > bouncer.position.x &&
	      ball.position.x < bouncer.position.x + bouncer.size.x)
	    ball.speed.x *= -1;
	}
    }
  if (network)
    collide_batches(fb, *network);
  fb.oldest = oldest;
  fb.wclock += 1;
  return (GO_ON);
}

