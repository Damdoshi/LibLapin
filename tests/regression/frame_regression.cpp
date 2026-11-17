#include		"lapin.h"
#include		"flashback.hpp"
#include		<sstream>
#include		<iostream>
#include		<vector>
#include		<stdexcept>
#include		<cstdint>

#define CHECK(x)                                                        \
  do                                                                     \
    {                                                                    \
      if (!(x))                                                          \
        throw std::runtime_error(std::string("line ") +                   \
                                 std::to_string(__LINE__) + ": " #x);    \
    }                                                                    \
  while (0)

extern "C" t_bunny_response flashback_loop(Flashback&);
struct			Value : hbs::Serialisable
{
  int			value = 0;
  Value() = default;
  explicit Value(int v) : value(v)
  {
  }
  std::ostream & Write(std::ostream & out) const override
  {
    return (out << value);
  }
};
struct			RandomState : hbs::Serialisable
{
  uint64_t		state = 0x123456789abcdef0ULL;
  std::ostream & Write(std::ostream & out) const override
  {
    return (out << state);
  }
};
// A deterministic, integer-only generator. All draws of one tick mutate the
// same working state. Only its beginning state needs to be retained for replay.
static uint64_t			draw(hbs::Frame<RandomState, 32> &random)
{
  uint64_t		z = (random.Now()->state += 0x9e3779b97f4a7c15ULL);
  z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
  z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
  return (z ^ (z >> 31));
}

static void			flashback_replay()
{
  t_bunny_window	window{};
  window.buffer.width = 10000;
  window.buffer.height = 10000;
  Flashback		fb{};
  fb.window = &window;
  std::ostringstream	recorder;
  BallBase		initial;
  initial.position = {100, 100};
  initial.speed = {1, 0};
  initial.color = 0;
  fb.balls.emplace_back(fb.wclock, recorder, initial);
  for (int i = 0; i < 20; ++i)
    {
      flashback_loop(fb);
      const BallBase	&display = std::as_const(fb.balls[0]);
      (void)display;
    }
  const auto		&view = fb.balls[0];
  CHECK(view.Now()->position.x == 120);
  fb.wclock = 10;
  while (fb.wclock != 20)
    flashback_loop(fb);
  CHECK(view.Now()->position.x == 120);
  fb.wclock = 0;
  while (fb.wclock != 20)
    flashback_loop(fb);
  CHECK(view.Now()->position.x == 120);
  for (int i = 0; i < 300; ++i)
    flashback_loop(fb);
  CHECK(!recorder.str().empty());
  fb.wclock = fb.oldest;
  CHECK(fb.balls[0].Now() != nullptr);
}

static void			const_and_sparse()
{
  hbs::WorldClock	clock;
  std::ostringstream	log;
  hbs::Frame<Value, 8> frame(clock, log, Value{0});
  frame.Now()->value = 1;
  clock = 10;
  frame.Now()->value = 10;
  const auto		&view = frame;
  clock = 5;
  const Value		&historical = view;
  CHECK(historical.value == 1);
  CHECK(view.Now()->value == 1);
  frame.Now()->value = 50;
  clock = 0;
  CHECK(view.Now()->value == 0);
  CHECK(frame.Now()->value == 0);
  CHECK(log.str().empty());
}

static void			circular_and_assignment()
{
  for (int capacity_case = 0; capacity_case < 2; ++capacity_case)
    {
      hbs::WorldClock	clock;
      std::ostringstream	log;
      hbs::Frame<Value, 4> frame(clock, log, Value{0});
      for (int tick = 0; tick < 30; ++tick)
	{
	  if (capacity_case)
	    frame = Value{tick + 1};
	  else
	    frame.Now()->value = tick + 1;
	  ++clock;
	}
      CHECK(frame.OldestTick() == 26);
      CHECK(log.str().find("'tick':0") != std::string::npos);
      clock = 26;
      CHECK(frame.Now()->value == 26);
      clock = 25;
      bool		rejected = false;
      try
	{
	  (void)frame.Now();
	}
      catch (const hbs::ExcessiveLag&)
	{
	  rejected = true;
	}
      CHECK(rejected);
    }
  hbs::WorldClock	clock;
  std::ostringstream	log;
  hbs::Frame<Value, 1> single(clock, log, Value{7});
  for (int i = 0; i < 1000; ++i)
    single.Now()->value = 8;
  CHECK(log.str().empty());
  clock = 1000000;
  single.Now()->value = 9;
  CHECK(single.OldestTick() == 1);
  clock = 5;
  CHECK(single.Now()->value == 8);
}

static void			lazy_rewinds()
{
  hbs::WorldClock	clock;
  std::ostringstream	log;
  hbs::Frame<Value, 32> frame(clock, log, Value{0});
  for (int i = 0; i < 10; ++i)
    {
      frame.Now()->value = i + 1;
      ++clock;
    }
  clock = 7;
  clock = 3;
  clock = 5;
  CHECK((static_cast<const hbs::Frame<Value, 32>&>(frame).Now()->value == 3));
  CHECK(frame.Now()->value == 3);
  clock.Reset();
  CHECK(frame.Now()->value == 0);
}

static void			copy_and_lifetime()
{
  hbs::WorldClock	clock;
  std::ostringstream	log;
  std::vector<hbs::Frame<Value, 8>>	frames;
  for (int i = 0; i < 100; ++i)
    frames.emplace_back(clock, log, Value{i});
  for (auto &f : frames)
    f.Now()->value += 100;
  ++clock;
  for (auto &f : frames)
    f.Now()->value += 100;
  clock = 0;
  for (int i = 0; i < 100; ++i)
    CHECK(frames[i].Now()->value == i);
  for (int i = 0; i < 50; ++i)
    frames.pop_back();
  for (int i = 0; i < 1000; ++i)
    {
      clock = 10;
      clock = 0;
    }
  for (int i = 0; i < 50; ++i)
    CHECK(frames[i].Now()->value == i);
  hbs::WorldClock	copy = clock;
  copy = 10000000000ULL;
  CHECK(copy > (hbs::Tick)clock);
  copy = 0;
  CHECK(clock == 0);
  auto			*short_clock = new hbs::WorldClock;
  auto			*detached = new hbs::Frame<Value, 4>(*short_clock, log, Value{1});
  delete short_clock;
  delete detached; // Destruction must not dereference the expired clock.
}

static void			random_replay()
{
  hbs::WorldClock	clock;
  std::ostringstream	log;
  hbs::Frame<RandomState, 32> random(clock, log, RandomState{});
  std::vector<std::vector<uint64_t>>	reference;
  for (int tick = 0; tick < 20; ++tick)
    {
      reference.emplace_back();
      for (int j = 0; j < 1 + tick % 7; ++j)
	reference.back().push_back(draw(random));
      ++clock;
    }
  clock = 5;
  for (int tick = 5; tick < 20; ++tick)
    {
      for (int j = 0; j < 1 + tick % 7; ++j)
	CHECK(draw(random) == reference[tick][j]);
      ++clock;
    }
}

int				main()
{
  try
    {
      flashback_replay();
      std::cout << "PASS: original flashback loop, identical replay and recording\n";
      const_and_sparse();
      std::cout << "PASS: const conversions and sparse ticks preserve earlier states\n";
      circular_and_assignment();
      std::cout << "PASS: bounded circular history, assignments, capacity one and large gaps\n";
      lazy_rewinds();
      std::cout << "PASS: lazily observed rewinds and reset\n";
      copy_and_lifetime();
      std::cout << "PASS: history copies, container relocation and clock observer lifetime\n";
      random_replay();
      std::cout << "PASS: multiple random draws per tick replay identically\n";
    }
  catch (const std::exception & error)
    {
      std::cerr << "FAIL: " << error.what() << '\n';
      return (1);
    }
}
