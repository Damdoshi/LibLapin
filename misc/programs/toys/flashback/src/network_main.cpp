#include		"scenario.hpp"
#include		<algorithm>
#include		<array>
#include		<csignal>
#include		<cstring>
#include		<fcntl.h>
#include		<iostream>
#include		<memory>
#include		<poll.h>
#include		<sstream>
#include		<stdexcept>
#include		<string>
#include		<unistd.h>

namespace
{
  volatile sig_atomic_t		running = 1;

  void				stop(int)
  {
    running = 0;
  }
  // Demo fixtures only. Production supplies the existing externally provisioned accounts.
  // The first three accounts submit the red, green and blue batches.
  constexpr std::array		names{"alice", "bob", "carol", "arbiter", "outsider"};
  constexpr size_t		player_count = FlashbackState::BatchCount;
  constexpr size_t		seat_count = player_count + 1; // Includes the optional arbiter.

  size_t			account_slot(const char		*name)
  {
    const auto		found = std::find_if(names.begin(), names.end(), [name](const char *known)
      {
	return (!std::strcmp(name, known));
      });
    return (found - names.begin());
  }

  bool				account(const char		*name,
					t_bunny_identity	&identity)
  {
    if (!name)
      return (false);
    for (const auto *known : names)
      if (!std::strcmp(name, known))
	{
	  identity = {};
	  std::strcpy(identity.identity, name);
	  const std::string	secret = std::string("flashback-demo-") + name;
	  std::strcpy(identity.secret, secret.c_str());
	  return (true);
	}
    return (false);
  }

  constexpr auto		lobby_command = BSCT_LAST_STANDARD_COMMAND;
  constexpr size_t		lobby_offset = sizeof(t_bunny_ciphered_standard_command_header);
  constexpr size_t		lobby_size = lobby_offset + 4;
  enum class			LobbyMessage : char
    {
      Ready			= 'R',
      Start			= 'S',
      Closed			= 'C'
    };

  bool				send_lobby(t_bunny_identity	&identity,
					   LobbyMessage		message)
  {
    t_bunny_standard_command	command{};

    command.command = lobby_command;
    command.declared_sending_date = bunny_get_time() / 1e9;
    const char		payload[] = {'F', 'B', 1, static_cast<char>(message)};

    std::memcpy(reinterpret_cast<char*>(&command) + lobby_offset, payload, sizeof(payload));
    return (bunny_cipher_standard_command(&identity, &command, lobby_size, BH_DJB2, BS_XOR) &&
	    bunny_network_write(identity.info, &command, lobby_size));
  }

  bool				read_lobby(const t_bunny_standard_command	&command,
					   size_t				size,
					   bool					ciphered,
					   LobbyMessage				&message)
  {
    if (!ciphered || size != lobby_size || command.command != lobby_command)
      return (false);
    const auto		*payload = reinterpret_cast<const char*>(&command) + lobby_offset;
    if (std::memcmp(payload, "FB\1", 3))
      return (false);
    message = static_cast<LobbyMessage>(payload[3]);
    return (true);
  }

  struct			Seat
  {
    t_bunny_network_info	address{};
    t_bunny_participant_id	participant = 0;

    bool			Ready() const
    {
      return (participant && bunny_network_get_participant(address) == participant);
    }
  };

  struct			NullBuffer : std::streambuf
  {
    int_type			overflow(int_type c) override
    {
      return (traits_type::not_eof(c));
    }
  };

  struct			Connection
  {
    t_bunny_network_info	address{};

    ~Connection()
    {
      if (address.socklen)
	bunny_network_close(address);
    }
  };

  uint16_t			port_number(const char *text)
  {
    const std::string	value = text ? text : "6502";
    size_t		end = 0;
    const auto		port = std::stoul(value, &end);

    if (end != value.size() || !port || port > 65535)
      throw std::invalid_argument("Invalid port");
    return ((uint16_t)port);
  }

  t_bunny_network_info		open(uint16_t	port,
				     const char	*host)
  {
    auto		address = bunny_network_open(BP_UDP_RELIABLE,
						     BUNNY_NETWORK_GROUP_MAX_PACKET_SIZE,
						     0, 10000, true, port, host);

    if (!address.socklen)
      throw std::runtime_error(std::string("Network open: ") + std::strerror(errno));
    return (address);
  }

  void				serve(uint16_t port)
  {
    Connection		server{open(port, nullptr)};
    const auto		group = bunny_network_group_create(true);
    if (!group)
      throw std::runtime_error("Group creation failed");
    std::array<Seat, seat_count>	seats{};
    bool		playing = false;
    bunny_network_set_group_response([](const t_bunny_group_result *result, void*)
      {
	if (result->status == BGS_DELIVERY_FAILED || result->status == BGS_REPORT_FAILED)
	  std::cerr << "RELAY_ERROR group=" << result->group << " request=" << result->request
	  << " message=" << result->message << " recipient=" << result->recipient
	  << " error=" << result->errno_code << '\n';
      }, nullptr);
    std::cout << "SERVER " << port << " GROUP " << group << '\n';
    while (running)
      {
	bunny_network_poll(10);
	while (bunny_network_inbox())
	  {
	    auto		communication = bunny_network_read();
	    std::unique_ptr<char, void(*)(char*)> bytes(communication.data, [](char *p)
	      {
		bunny_free(p);
	      });
	    if (communication.comtype != BCT_MESSAGE)
	      continue;
	    auto		*command = (t_bunny_standard_command*)bytes.get();
	    auto		*identity = bunny_network_get_identity(communication.info);
	    if (!identity && communication.size == sizeof(t_bunny_challenge_request_command) &&
		command->command == BSCT_CHALLENGE_REQUEST && !command->ciphered &&
		std::memchr(command->challenge_request.identity, 0, IDENTITY_SIZE))
	      {
		t_bunny_identity	known{};
		if (account(command->challenge_request.identity, known))
		  identity = bunny_network_bind_identity(communication.info, &known);
	      }
	    if (!identity)
	      continue;
	    const bool		ciphered =
	      communication.size >= sizeof(t_bunny_clear_standard_command_header) && command->ciphered;
	    const auto		handled =
	      bunny_handle_standard_command(identity, command, communication.size, BH_DJB2, BS_XOR);
	    // The group callback may close peers: reacquire identities after handling.
	    identity = bunny_network_get_identity(communication.info);
	    LobbyMessage	lobby;
	    if (handled != BSCH_TO_BE_DONE || !identity || identity->validated != BIS_IDENTITY_CONFIRMED ||
		!read_lobby(*command, communication.size, ciphered, lobby) || lobby != LobbyMessage::Ready)
	      continue;
	    const auto		slot = account_slot(identity->identity);
	    if (slot >= seats.size())
	      continue;
	    const auto		participant = bunny_network_get_participant(communication.info);
	    auto		&seat = seats[slot];
	    if (seat.participant == participant)
	      continue;
	    if (playing || seat.Ready())
	      {
		if (!send_lobby(*identity, LobbyMessage::Closed))
		  std::cerr << "LOBBY_SEND_ERROR " << identity->identity << '\n';
		continue;
	      }
	    seat = {communication.info, participant};
	    std::cout << "READY " << identity->identity << '\n';
	    if (!std::all_of(seats.begin(), seats.begin() + player_count, [](const Seat &s)
	      {
		return (s.Ready());
	      }))
	      continue;

	    for (size_t i = 0; i < seats.size(); ++i)
	      if (seats[i].Ready())
		{
		  const unsigned	rights = i < player_count ? BGR_SEND | BGR_RECEIVE : BGR_RECEIVE;
		  if (!bunny_network_group_set_member(group, seats[i].participant, rights))
		    throw std::runtime_error("Group admission failed");
		  std::cout << "JOIN " << names[i] << ' ' << seats[i].participant << ' ' << rights << '\n';
		}
	    for (const auto &member : seats)
	      if (member.Ready() &&
		  !send_lobby(*bunny_network_get_identity(member.address), LobbyMessage::Start))
		throw std::runtime_error("Start command failed");
	    playing = true;
	  }
      }
    bunny_network_set_group_response(nullptr, nullptr);
    bunny_network_group_destroy(group);
  }

  struct			Client
  {
    NullBuffer		buffer;
    std::ostream	recorder{&buffer};
    t_bunny_window	screen{};
    Flashback		world{};
    std::unique_ptr<FlashbackScenario>
				scenario;
    Connection		connection;
    t_bunny_identity	identity{};
    t_bunny_group_id	group = 1;
    const size_t	slot;
    bool		announced = false,
			playing = false,
			failed = false,
			quit = false;
    double		auth_started = bunny_get_time() / 1e9;

    Client(const char	*name,
	   const char	*host,
	   uint16_t	port)
      : slot(account_slot(name))
    {
      if (!account(name, identity))
	throw std::invalid_argument("Demo name: alice, bob, carol, arbiter or outsider");
      identity.auth_side = BAS_CLIENT;
      identity.validated = BIS_AWAITING_CONFIRMATION;
      connection.address = open(port, host);
      identity.info = connection.address;
      screen.buffer.width = 1440;
      screen.buffer.height = 900;
      world.window = &screen;
      scenario = std::make_unique<FlashbackScenario>(world, recorder);
      t_bunny_challenge_request_command	request{};
      request.command = BSCT_CHALLENGE_REQUEST;
      std::strcpy(request.identity, name);
      if (!bunny_network_write(connection.address, &request, sizeof(request)))
	throw std::runtime_error("Challenge request failed");
    }

    void			message(t_bunny_network_info	address,
					void			*data,
					size_t			size)
    {
      if (bunny_infocmp(address, connection.address))
	return;
      auto		*command = (t_bunny_standard_command*)data;
      const bool	ciphered = size >= sizeof(t_bunny_clear_standard_command_header) && command->ciphered;
      const auto	handled = bunny_handle_standard_command(&identity, command, size, BH_DJB2, BS_XOR);
      if (handled == BSCH_FAILURE)
	{
	  std::cerr << "PROTOCOL_ERROR " << std::strerror(errno) << '\n';
	  failed = true;
	  return;
	}
      if (identity.validated == BIS_IDENTITY_REFUSED)
	{
	  std::cerr << "AUTH_REFUSED\n";
	  failed = true;
	  return;
	}
      if (identity.validated == BIS_IDENTITY_CONFIRMED && !announced)
	{
	  announced = true;
	  std::cout << "AUTH " << identity.identity << '\n';
	  if (slot < seat_count && !send_lobby(identity, LobbyMessage::Ready))
	    {
	      std::cerr << "LOBBY_SEND_ERROR\n";
	      failed = true;
	      return;
	    }
	}
      if (handled != BSCH_TO_BE_DONE)
	return;
      LobbyMessage	lobby;
      if (command->command == lobby_command && announced && slot < seat_count &&
	  read_lobby(*command, size, ciphered, lobby))
	{
	  if (lobby == LobbyMessage::Start && !playing)
	    {
	      playing = true;
	      std::cout << "START " << identity.identity << " 0\n";
	    }
	  else if (lobby == LobbyMessage::Closed && !playing)
	    {
	      std::cerr << "LOBBY_CLOSED\n";
	      failed = true;
	    }
	}
      else if (command->command == BSCT_GROUP_MESSAGE)
	{
	  t_bunny_group_message	event{};
	  if (!bunny_network_group_read(command, size, &event) ||
	      event.group != group || !scenario->Receive(event))
	    {
	      std::cerr << "RESYNC_REQUIRED " << std::strerror(errno) << '\n';
	      failed = true;
	      return;
	    }
	  std::cout << "EVENT " << identity.identity << ' ' << event.message << ' ' << event.sender << '\n';
	}
      else if (command->command == BSCT_GROUP_RESULT)
	{
	  t_bunny_group_result	result{};
	  if (!bunny_network_group_read_result(command, size, &result))
	    {
	      failed = true;
	      return;
	    }
	  std::cout << "RESULT " << identity.identity << ' ' << result.request << ' ' << result.message << ' '
		    << result.status << ' ' << result.queued << ' ' << result.recipients << ' '
		    << result.errno_code << '\n';
	  if (result.status == BGS_DELIVERY_FAILED ||
	      (result.status == BGS_ACCEPTED && result.queued < result.recipients))
	    failed = true;
	}
    }

    void			poll(double timeout = 0)
    {
      bunny_network_poll(timeout);
      while (bunny_network_inbox())
	{
	  auto			communication = bunny_network_read();
	  std::unique_ptr<char, void(*)(char*)> data(communication.data, [](char *p)
	    {
	      bunny_free(p);
	    });
	  if (communication.comtype == BCT_MESSAGE)
	    message(communication.info, data.get(), communication.size);
	  else if (communication.comtype == BCT_NETDISCONNECTED &&
		   !bunny_infocmp(communication.info, connection.address))
	    failed = true;
	}
      if (!announced && bunny_get_time() / 1e9 - auth_started >= 10)
	{
	  std::cerr << "AUTH_TIMEOUT\n";
	  failed = true;
	}
    }

    void			state()
    {
      std::cout << "STATE " << identity.identity << ' ' << (hbs::Tick)world.wclock
		<< ' ' << scenario->Checksum() << ' ' << scenario->Mask();
      for (auto owner : scenario->State().owners)
	std::cout << ' ' << (owner ? FlashbackState::BatchSize : 0);
      std::cout << '\n';
    }

    void			send(hbs::Tick	tick,
				     const void	*data,
				     size_t	size)
    {
      if (!playing)
	{
	  std::cerr << "WAITING_FOR_START\n";
	  return;
	}
      const hbs::Tick	now = world.wclock;
      if (tick < scenario->Oldest() || (tick > now && tick - now > MAX_HISTORY * 4ULL))
	{
	  std::cerr << "INPUT_OUTSIDE_HISTORY\n";
	  return;
	}
      const auto request = bunny_network_group_write(&identity, group, data, size, true, BH_DJB2, BS_XOR);
      if (!request)
	std::cerr << "SEND_ERROR " << std::strerror(errno) << '\n';
      else
	std::cout << "SENT " << identity.identity << ' ' << request << '\n';
    }

    void			wall(hbs::Tick	tick,
				     unsigned	mask)
    {
      if (mask > 7)
	{
	  std::cerr << "Expected: wall TICK MASK(0..7)\n";
	  return;
	}
      const auto	bytes = FlashbackScenario::Encode(tick, mask);
      send(tick, bytes.data(), bytes.size());
    }

    void			spawn(hbs::Tick	tick,
				      uint64_t	seed)
    {
      if (slot >= player_count)
	{
	  std::cerr << "SPAWN_REQUIRES_PLAYER\n";
	  return;
	}
      const auto	bytes = FlashbackScenario::EncodeSpawn(tick, slot, seed);
      send(tick, bytes.data(), bytes.size());
    }

    void			toggle_wall(hbs::Tick	tick,
					    unsigned	index)
    {
      const auto	bytes = FlashbackScenario::EncodeToggleWall(tick, index);
      send(tick, bytes.data(), bytes.size());
    }

    void			rewind_walls()
    {
      wall(scenario->RecentTick(MAX_HISTORY), scenario->Mask() ? 0 : 7);
    }

    void			line(const std::string &line)
    {
      std::istringstream input(line);
      std::string	command;
      input >> command;
      if (command == "quit")
	{
	  quit = true;
	  return;
	}
      if (command == "state")
	{
	  state();
	  return;
	}
      if (command == "step")
	{
	  unsigned		count = 0;
	  if (!(input >> count) || count > 10000 || !playing)
	    {
	      std::cerr << "INVALID_STEP\n";
	      return;
	    }
	  for (unsigned i = 0; i < count; ++i)
	    if (!scenario->Step())
	      {
		failed = true;
		break;
	      }
	  state();
	  return;
	}
      if (command == "wall")
	{
	  uint64_t		tick;
	  unsigned		mask;
	  if (input >> tick >> mask)
	    wall(tick, mask);
	  else
	    std::cerr << "Expected: wall TICK MASK(0..7)\n";
	  return;
	}
      if (command == "toggle")
	{
	  uint64_t		tick;
	  unsigned		wall;
	  if (input >> tick >> wall && wall >= 1 && wall <= world.bouncers.size())
	    toggle_wall(tick, wall - 1);
	  else
	    std::cerr << "Expected: toggle TICK WALL(1..3)\n";
	  return;
	}
      if (command == "rewind-walls")
	{
	  rewind_walls();
	  return;
	}
      if (command == "spawn")
	{
	  uint64_t		tick, seed;
	  if (input >> tick >> seed)
	    spawn(tick, seed);
	  else
	    std::cerr << "Expected: spawn TICK SEED\n";
	  return;
	}
      if (!command.empty())
	std::cerr
	  << "Commands: step N | spawn TICK SEED | wall TICK MASK(0..7) | toggle TICK WALL(1..3) | rewind-walls | state | quit\n";
    }
  };

  void				headless(Client &client)
  {
    const int		flags = fcntl(STDIN_FILENO, F_GETFL);
    if (flags >= 0)
      fcntl(STDIN_FILENO, F_SETFL, flags | O_NONBLOCK);
    std::string		pending;
    while (running && !client.failed && !client.quit)
      {
	client.poll(5);
	char		bytes[512];
	const auto	count = read(STDIN_FILENO, bytes, sizeof(bytes));
	if (count == 0)
	  {
	    client.quit = true;
	    break;
	  }
	if (count < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)
	  throw std::runtime_error("stdin read failed");
	if (count > 0)
	  pending.append(bytes, count);
	size_t		end;
	while ((end = pending.find('\n')) != std::string::npos)
	  {
	    client.line(pending.substr(0, end));
	    pending.erase(0, end + 1);
	  }
	if (pending.size() > 4096)
	  throw std::runtime_error("Input line too long");
      }
    if (flags >= 0)
      fcntl(STDIN_FILENO, F_SETFL, flags);
  }
#ifndef FLASHBACK_HEADLESS_ONLY
  extern "C"
  t_bunny_response		flashback_display(Flashback &);

  t_bunny_response		key(t_bunny_event_state	state,
				    t_bunny_keysym	key,
				    void		*data)
  {
    auto		&client = *(Client*)data;
    if (state == GO_DOWN)
      return (GO_ON);
    if (key == BKS_ESCAPE)
      return (EXIT_ON_SUCCESS);
    if (key == BKS_F4)
      client.spawn(client.world.wclock, bunny_get_time());
    else if (key >= BKS_F5 && key <= BKS_F7)
      {
	const unsigned	index = key - BKS_F5;
	client.toggle_wall(client.scenario->RecentTick(20u << index), index);
      }
    else if (key == BKS_F8)
      client.rewind_walls();
    return (GO_ON);
  }

  t_bunny_response		loop(void *data)
  {
    auto		&client = *(Client*)data;
    client.poll();
    if (client.failed)
      return (EXIT_ON_ERROR);
    if (client.playing && !client.scenario->Step())
      return (EXIT_ON_ERROR);
    return (running ? GO_ON : EXIT_ON_SUCCESS);
  }

  t_bunny_response		display(void *data)
  {
    return (flashback_display(((Client*)data)->world));
  }

  t_bunny_response		close_window(const t_bunny_window*,
					     void*)
  {
    return (EXIT_ON_SUCCESS);
  }

  t_bunny_response		message(t_bunny_network_info	address,
					void			*bytes,
					size_t			size,
					void			*data)
  {
    auto		&client = *(Client*)data;
    client.message(address, bytes, size);
    bunny_free(bytes);
    return (client.failed ? EXIT_ON_ERROR : GO_ON);
  }

  t_bunny_response		connect(t_bunny_network_info,
					t_bunny_event_state	state,
					void			*data)
  {
    if (state == DISCONNECTED)
      ((Client*)data)->failed = true;
    return (GO_ON);
  }

  void				graphical(Client &client)
  {
    const std::string	title = std::string("Flashback - ") + client.identity.identity +
      " - F4 balles, F5/F6/F7/F8 murs";
    auto		*window = bunny_start(1440, 900, false, title.c_str());

    if (!window)
      throw std::runtime_error("Window creation failed");
    client.world.window = window;
    t_bunny_context	context{};
    context.key = key;
    context.loop = loop;
    context.display = display;
    context.close = close_window;
    context.net_message = message;
    context.net_connect = connect;
    bunny_set_context(&context);
    bunny_loop(window, 50, &client);
    bunny_stop(window);
    client.world.window = &client.screen;
  }
#endif
}

int				main(int	argc,
				     char	**argv)
{
  std::cout.setf(std::ios::unitbuf);
  std::signal(SIGINT, stop);
  std::signal(SIGTERM, stop);
  try
    {
      if (argc >= 2 && !std::strcmp(argv[1], "--server"))
	{
	  serve(port_number(argc > 2 ? argv[2] : nullptr));
	  return (0);
	}
      if (argc < 3 || (std::strcmp(argv[1], "--headless") && std::strcmp(argv[1], "--client")))
	{
	  std::cerr << "Usage: --server [PORT] | --client NAME [HOST [PORT]] | --headless NAME [HOST [PORT]]\n";
	  return (1);
	}
      Client client(argv[2], argc > 3 ? argv[3] : "127.0.0.1", port_number(argc > 4 ? argv[4] : nullptr));
      if (!std::strcmp(argv[1], "--headless"))
	headless(client);
#ifndef FLASHBACK_HEADLESS_ONLY
      else
	graphical(client);
#else
      else
	throw std::invalid_argument("This build supports --headless only");
#endif
      return (client.failed ? 2 : 0);
    }
  catch (const std::exception &error)
    {
      std::cerr << error.what() << '\n';
      return (1);
    }
}
