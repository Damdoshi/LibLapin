#include		"scenario.hpp"
#include		<algorithm>
#include		<cerrno>
#include		<limits>
#include		<utility>

extern "C"
t_bunny_response		flashback_loop(Flashback &);

static constexpr std::array<unsigned, FlashbackState::BatchCount>
				colors{RED, GREEN, BLUE};

static uint64_t			random_value(uint64_t		&state)
{
  uint64_t		value = (state += 0x9e3779b97f4a7c15ULL);
  value = (value ^ (value >> 30)) * 0xbf58476d1ce4e5b9ULL;
  value = (value ^ (value >> 27)) * 0x94d049bb133111ebULL;
  return (value ^ (value >> 31));
}

static void			write_u64(char		*bytes,
					  uint64_t	value)
{
  for (int i = 7; i >= 0; --i)
    {
      bytes[i] = static_cast<char>(value & 255);
      value >>= 8;
    }
}

static uint64_t			read_u64(const unsigned char	*bytes)
{
  uint64_t		value = 0;

  for (size_t i = 0; i < 8; ++i)
    value = (value << 8) | bytes[i];
  return (value);
}

FlashbackScenario::FlashbackScenario(Flashback		&fb,
				     std::ostream	&log)
  : world(fb), state(fb.wclock, log)
{
  if (!fb.window || fb.window->buffer.width < 100 || fb.window->buffer.height < 100 ||
      fb.window->buffer.width > 1000000 || fb.window->buffer.height > 1000000 ||
      (hbs::Tick)fb.wclock != 0 || !fb.balls.empty() || !fb.bouncers.empty() || fb.network_state)
    throw std::invalid_argument("Scenario needs an empty world at tick zero and bounded dimensions");
  // Slots stay at stable indices, including before their birth tick.
  const size_t		slots = FlashbackState::BatchCount * FlashbackState::BatchSize;
  fb.balls.reserve(slots);
  for (size_t i = 0; i < slots; ++i)
    fb.balls.emplace_back(fb.wclock, log);
  for (size_t i = 0; i < colors.size(); ++i)
    {
      BouncerBase	bouncer;
      bouncer.position = {(int)((i + 1) * fb.window->buffer.width / 4), 0};
      bouncer.speed = {0, 0};
      bouncer.size = {50, (int)fb.window->buffer.height};
      bouncer.color = colors[i];
      fb.bouncers.emplace_back(fb.wclock, log, bouncer);
    }
  fb.network_state = &state;
  fb.oldest = 0;
}
FlashbackScenario::~FlashbackScenario(void)
{
  world.network_state = nullptr;
}

hbs::Tick			FlashbackScenario::Oldest(void) const
{
  hbs::Tick		tick = state.OldestTick();
  for (const auto &ball : world.balls)
    tick = std::max(tick, ball.OldestTick());
  for (const auto &bouncer : world.bouncers)
    tick = std::max(tick, bouncer.OldestTick());
  return (tick);
}

hbs::Tick			FlashbackScenario::RecentTick(hbs::Tick rewind) const
{
  const hbs::Tick	now = world.wclock;
  // Leave room for the peers' clocks and for transport within the history window.
  rewind = std::min<hbs::Tick>(rewind, MAX_HISTORY / 2);
  return (std::max(now - std::min(now, rewind), Oldest()));
}

void				FlashbackScenario::Spawn(FlashbackState	&snapshot,
							 const Event	&event)
{
  const size_t		first = event.value * FlashbackState::BatchSize;
  uint64_t		seed = event.seed;
  for (size_t i = first; i < first + FlashbackState::BatchSize; ++i)
    {
      BallBase		ball;

      ball.position =
	{
	  (int)(random_value(seed) % world.window->buffer.width),
	  (int)(random_value(seed) % world.window->buffer.height)
	};
      ball.speed = {(int)(random_value(seed) % 15) - 7,
		    (int)(random_value(seed) % 11) - 5};
      if (!ball.speed.x)
	ball.speed.x = 1;
      if (!ball.speed.y)
	ball.speed.y = -1;
      ball.color = colors[event.value];
      world.balls[i] = ball;
    }
  snapshot.owners[event.value] = event.sender;
}

void				FlashbackScenario::Prune(void)
{
  const auto		oldest = Oldest();
  while (!events.empty() && events.begin()->first.first < oldest)
    {
      seen.erase(events.begin()->first.second);
      events.erase(events.begin());
    }
}

bool				FlashbackScenario::Step(void)
{
  const hbs::Tick	tick = world.wclock;
  if (tick == std::numeric_limits<hbs::Tick>::max())
    {
      errno = EOVERFLOW;
      return (false);
    }
  // Keep the rewind window bounded even when no balls are active yet.
  FlashbackState	&snapshot = state;
  for (auto entry = events.lower_bound({tick, 0}); entry != events.end() && entry->first.first == tick; ++entry)
    {
      const Event	&event = entry->second;
      if (event.kind == Kind::Wall)
	snapshot.mask = event.value;
      else if (event.kind == Kind::ToggleWall)
	snapshot.mask ^= 1u << event.value;
      else if (!snapshot.owners[event.value])
	Spawn(snapshot, event);
    }
  flashback_loop(world);
  world.oldest = Oldest();
  Prune();
  return (true);
}

std::array<char, 16>		FlashbackScenario::Encode
  (hbs::Tick			tick,
   unsigned			mask)
{
  std::array<char, 16>	bytes{'F', 'B', static_cast<char>(Kind::Wall), static_cast<char>(mask)};

  write_u64(bytes.data() + 8, tick);
  return (bytes);
}

std::array<char, 16>		FlashbackScenario::EncodeToggleWall
  (hbs::Tick			tick,
   unsigned			wall)
{
  auto			bytes = Encode(tick, wall);

  bytes[2] = static_cast<char>(Kind::ToggleWall);
  return (bytes);
}

std::array<char, 24>		FlashbackScenario::EncodeSpawn
  (hbs::Tick			tick,
   unsigned			batch,
   uint64_t			seed)
{
  std::array<char, 24>	bytes{'F', 'B', static_cast<char>(Kind::Spawn), static_cast<char>(batch)};

  write_u64(bytes.data() + 8, tick);
  write_u64(bytes.data() + 16, seed);
  return (bytes);
}

bool				FlashbackScenario::Receive(const t_bunny_group_message &message)
{
  if (!message.message || !message.data || message.size < 16)
    {
      errno = EPROTO;
      return (false);
    }
  const auto		*bytes = (const unsigned char*)message.data;
  if (bytes[0] != 'F' || bytes[1] != 'B' || bytes[4] || bytes[5] || bytes[6] || bytes[7])
    {
      errno = EPROTO;
      return (false);
    }
  const auto		kind = static_cast<Kind>(bytes[2]);
  const bool		wall = kind == Kind::Wall && message.size == 16 && bytes[3] <= 7;
  const bool toggle = kind == Kind::ToggleWall && message.size == 16 && bytes[3] < world.bouncers.size();
  const bool		spawn = kind == Kind::Spawn && message.size == 24 &&
  bytes[3] < FlashbackState::BatchCount && message.sender;
  if (!wall && !toggle && !spawn)
    {
      errno = EPROTO;
      return (false);
    }
  const hbs::Tick	tick = read_u64(bytes + 8);
  const Event		event{kind, bytes[3], message.sender, spawn ? read_u64(bytes + 16) : 0};
  auto			duplicate = seen.find(message.message);
  if (duplicate != seen.end())
    {
      const auto	&entry = *duplicate->second;
      if (entry.first.first != tick || entry.second != event)
	{
	  errno = EPROTO;
	  return (false);
	}
      return (true);
    }
  const hbs::Tick	now = world.wclock;
  if (tick < Oldest())
    {
      errno = ERANGE;
      return (false);
    }
  if (tick > now && tick - now > MAX_HISTORY * 4ULL)
    {
      errno = ERANGE;
      return (false);
    }
  Prune();
  if (events.size() >= 4096)
    {
      errno = ENOBUFS;
      return (false);
    }
  try
    {
      const auto	entry = events.emplace(std::make_pair(tick, message.message), event).first;
      try
	{
	  seen.emplace(message.message, entry);
	}
      catch (...)
	{
	  events.erase(entry);
	  throw;
	}
    }
  catch (...)
    {
      errno = ENOMEM;
      return (false);
    }
  if (tick < now)
    {
      world.wclock = tick;
      while ((hbs::Tick)world.wclock < now)
	if (!Step())
	  return (false);
    }
  return (true);
}

uint64_t			FlashbackScenario::Checksum(void) const
{
  uint64_t		hash = 14695981039346656037ULL;
  auto			add = [&](uint64_t value)
    {
      for (int byte = 7; byte >= 0; --byte)
	{
	  hash ^= (value >> (byte * 8)) & 255;
	  hash *= 1099511628211ULL;
	}
    };
  const auto		&snapshot = State();
  add((hbs::Tick)world.wclock);
  add(snapshot.mask);
  for (auto owner : snapshot.owners)
    add(owner);
  for (size_t i = 0; i < world.balls.size(); ++i)
    {
      if (!snapshot.BallPresent(i))
	continue;
      const BallBase	&ball = std::as_const(world.balls[i]);
      add((uint32_t)ball.position.x);
      add((uint32_t)ball.position.y);
      add((uint32_t)ball.speed.x);
      add((uint32_t)ball.speed.y);
      add((uint32_t)ball.size.x);
      add((uint32_t)ball.size.y);
      add(ball.color);
    }
  return (hash);
}
