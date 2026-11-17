#ifndef				FLASHBACK_SCENARIO_HPP
# define			FLASHBACK_SCENARIO_HPP
# include			"flashback.hpp"
# include			<map>

// Game-specific scenario example. The relay itself never interprets these bytes.
class				FlashbackScenario
{
  Flashback			&world;
  hbs::Frame<FlashbackState>	state;

  enum class			Kind : unsigned char
    {
      Wall			= 1,
      Spawn			= 2,
      ToggleWall		= 3
    };
  struct			Event
  {
    Kind			kind;
    unsigned			value; // Wall mask, batch index, or wall index.
    t_bunny_participant_id	sender;
    uint64_t			seed;

    bool			operator==(const Event &) const = default;
  };
  using				Journal = std::map<std::pair<hbs::Tick, uint64_t>, Event>;
  Journal			events;
  std::map<uint64_t, Journal::iterator>
				seen;

  void				Spawn(FlashbackState	&,
				      const Event	&);
  void				Prune(void);

public:
  explicit FlashbackScenario(Flashback		&,
			     std::ostream	&);
  ~FlashbackScenario(void);
  FlashbackScenario(const FlashbackScenario &) = delete;
  FlashbackScenario		&operator=(const FlashbackScenario &) = delete;

  hbs::Tick			Oldest(void) const;
  hbs::Tick			RecentTick(hbs::Tick	rewind) const;
  const FlashbackState		&State(void) const
  {
    return (state);
  }

  unsigned			Mask(void) const
  {
    return (State().mask);
  }

  bool				Step(void);
  bool				Receive(const t_bunny_group_message &);
  uint64_t			Checksum(void) const;
  size_t			EventCount(void) const
  {
    return (events.size());
  }

  static std::array<char, 16>	Encode(hbs::Tick	tick,
				       unsigned		mask);
  static std::array<char, 16>	EncodeToggleWall(hbs::Tick	tick,
						 unsigned	wall);
  static std::array<char, 24>	EncodeSpawn(hbs::Tick		tick,
					    unsigned		batch,
					    uint64_t		seed);
};

#endif	//			FLASHBACK_SCENARIO_HPP
