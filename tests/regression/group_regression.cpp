#include		"lapin_private.h"
#include		"scenario.hpp"
#include		<arpa/inet.h>
#include		<algorithm>
#include		<iostream>
#include		<memory>
#include		<stdexcept>
#include		<string>
#include		<vector>

#define CHECK(x)                                                        \
  do                                                                     \
    {                                                                    \
      if (!(x))                                                          \
        throw std::runtime_error(std::string("line ") +                   \
                                 std::to_string(__LINE__) + ": " #x);    \
    }                                                                    \
  while (0)

static double		date = 10;
extern "C"
t_bunny_time			bunny_get_time()
{
  return ((t_bunny_time)(date * 1e9));
}

extern "C"
double				bunny_get_current_time()
{
  return (date);
}
Network			gl_network;
static Network		*writer = &gl_network;
static bool		capture_only = false;
static std::vector<char>	captured;
extern "C"
bool				bunny_network_writec(t_bunny_network_info	address,
						     const void			*bytes,
						     size_t			size,
						     t_bunny_written		callback,
						     void			*data)
{
  captured.assign((const char*)bytes, (const char*)bytes + size);
  if (capture_only)
    return (true);
  return (writer->SetMessage(network::Info(address.sockaddr, address.socklen), (const char*)bytes, size, callback, data));
}
struct			Received
{
  t_bunny_group_message	meta{};
  std::string		payload;
  bool			ciphered = false;
  std::vector<char>	packet;
};
struct			Client
{
  std::unique_ptr<Network>	net = std::make_unique<Network>();
  t_bunny_identity	identity{};
  network::Info		server;
  network::Info		address;
  std::vector<Received>	messages;
  std::vector<t_bunny_group_result>	results;
  int			invalid = 0;
  bool			paused = false;
  uint64_t		participant = 0;
  Client(const char *name, uint16_t port, t_bunny_protocol protocol)
  {
    std::strcpy(identity.identity, name);
    std::string		secret = std::string("secret-") + name;
    std::strcpy(identity.secret, secret.c_str());
    identity.auth_side = BAS_CLIENT;
    identity.validated = BIS_AWAITING_CONFIRMATION;
    server = net->Open({true, protocol, BUNNY_NETWORK_GROUP_MAX_PACKET_SIZE, 0, 3000, true}, port, "127.0.0.1");
    CHECK(server);
    identity.info = server;
  }

  void				challenge()
  {
    t_bunny_challenge_request_command	request{};
    request.command = BSCT_CHALLENGE_REQUEST;
    std::strcpy(request.identity, identity.identity);
    CHECK(net->SetMessage(server, (const char*) &request, sizeof(request)));
  }

  uint64_t			send(uint64_t		group,
				     const std::string	&payload,
				     bool		ciphered = false)
  {
    writer = net.get();
    return (bunny_network_group_write(&identity, group, payload.data(), payload.size(), ciphered, BH_DJB2, BS_XOR));
  }

  void				drain()
  {
    network::Communication	com;
    while (net->GetMessage(com))
      {
	if (com.type != BCT_MESSAGE)
	  continue;
	const bool encrypted = com.size >= sizeof(t_bunny_clear_standard_command_header) && ((t_bunny_standard_command*)com.data)->ciphered;
	writer = net.get();
	auto handled = bunny_handle_standard_command(&identity, (t_bunny_standard_command*)com.data, com.size, BH_DJB2, BS_XOR);
	if (handled == BSCH_FAILURE)
	  {
	    ++invalid;
	    continue;
	  }
	if (handled == BSCH_TO_BE_DONE)
	  {
	    auto		*command = (t_bunny_standard_command*)com.data;
	    if (command->command == BSCT_GROUP_MESSAGE)
	      {
		Received	received;
		CHECK(bunny_network_group_read(command, com.size, &received.meta));
		received.payload.assign((const char*)received.meta.data, received.meta.size);
		received.meta.data = nullptr;
		received.ciphered = encrypted;
		received.packet.assign(com.data, com.data + com.size);
		messages.push_back(std::move(received));
	      }
	    else if (command->command == BSCT_GROUP_RESULT)
	      {
		t_bunny_group_result	result{};
		CHECK(bunny_network_group_read_result(command, com.size, &result));
		results.push_back(result);
	      }
	  }
      }
  }
};
struct			Fixture
{
  network::Info		server;
  uint64_t		group = 0;
  std::vector<std::unique_ptr<Client>>	clients;
  std::vector<t_bunny_group_result>	observations;
  int			refused = 0;
  bool			close_on_accept = false;
  t_bunny_protocol	transport;
  explicit Fixture(t_bunny_protocol protocol = BP_UDP_RELIABLE) : transport(protocol)
  {
    server = gl_network.Open({true, protocol, BUNNY_NETWORK_GROUP_MAX_PACKET_SIZE, 0, 3000, true}, 0, "");
    CHECK(server);
    group = bunny_network_group_create(false);
    CHECK(group);
    bunny_network_set_group_response([](const t_bunny_group_result *r, void *data)
      {
	auto		&f = *(Fixture*)data;
	f.observations.push_back(*r);
	if (f.close_on_accept && r->status == BGS_ACCEPTED)
	  {
	    f.close_on_accept = false;
	    CHECK(bunny_network_group_destroy(f.group));
	    if (!f.clients.empty())
	      gl_network.Close(f.clients[0]->address);
	  }
      }, this);
    add("A", protocol);
    add("B", protocol);
    add("C", protocol);
    add("D", protocol);
    add("arbiter", protocol);
    add("unknown", protocol);
    for (size_t i = 0; i + 1 < clients.size(); ++i)
      clients[i]->challenge();
    pump(100);
    for (size_t i = 0; i + 1 < clients.size(); ++i)
      {
	CHECK(clients[i]->identity.validated == BIS_IDENTITY_CONFIRMED);
	CHECK(clients[i]->participant);
      }
    for (size_t i : {size_t(0), size_t(1), size_t(2)})
      CHECK(bunny_network_group_set_member(group, clients[i]->participant, BGR_SEND | BGR_RECEIVE));
    CHECK(bunny_network_group_set_member(group, clients[4]->participant, BGR_RECEIVE));
  }

  void				add(const char		*name,
				    t_bunny_protocol	protocol)
  {
    clients.push_back(std::make_unique<Client>(name, ntohs(server.sockaddr.sin_port), protocol));
  }

  Client			&a()
  {
    return (*clients[0]);
  }

  Client			&b()
  {
    return (*clients[1]);
  }

  Client			&c()
  {
    return (*clients[2]);
  }

  void				drain_server()
  {
    network::Communication	com;
    while (gl_network.GetMessage(com))
      {
	if (com.type != BCT_MESSAGE)
	  continue;
	auto		*command = (t_bunny_standard_command*)com.data;
	auto		*identity = bunny_network_get_identity(com.info);
	if (!identity && com.size == sizeof(t_bunny_challenge_request_command) && command->command == BSCT_CHALLENGE_REQUEST)
	  {
	    for (auto &client : clients)
	      if (std::strcmp(client->identity.identity, "unknown") &&
		  !std::memcmp(command->challenge_request.identity, client->identity.identity, IDENTITY_SIZE))
		{
		  t_bunny_identity	account = client->identity;
		  identity = bunny_network_bind_identity(com.info, &account);
		  CHECK(identity);
		  client->address = com.info;
		  break;
		}
	  }
	t_bunny_identity	unauthenticated{};
	if (!identity)
	  {
	    unauthenticated.info = com.info;
	    identity = &unauthenticated;
	  }
	writer = &gl_network;
	const auto	result = bunny_handle_standard_command(identity, command, com.size, BH_DJB2, BS_XOR);
	if (result == BSCH_FAILURE)
	  ++refused;
	const auto	participant = bunny_network_get_participant(com.info);
	if (participant)
	  for (auto &client : clients)
	    if (client->address == com.info)
	      client->participant = participant;
      }
  }

  void				pump(int iterations = 100)
  {
    for (int tick = 0; tick < iterations; ++tick)
      {
	date += 0.002;
	for (auto &client : clients)
	  if (!client->paused)
	    client->net->Poll(0, true);
	gl_network.Poll(0, true);
	drain_server();
	for (auto &client : clients)
	  if (!client->paused)
	    client->drain();
	// Kernel TCP ACK timers use real time, independently of our fake deadline clock.
	if (transport == BP_TCP_SIZED_PLUS_DATA)
	  ::poll(nullptr, 0, 1);
      }
  }

  std::vector<char>		request(Client			&client,
					const std::string	&data,
					bool			encrypted = false)
  {
    capture_only = true;
    CHECK(client.send(group, data, encrypted));
    capture_only = false;
    return (captured);
  }

  auto				direct(Client			&client,
				       std::vector<char>	bytes)
  {
    writer = &gl_network;
    auto		*identity = bunny_network_get_identity(client.address);
    CHECK(identity);
    return (bunny_handle_standard_command(identity, (t_bunny_standard_command*)bytes.data(), bytes.size(), BH_DJB2, BS_XOR));
  }
  ~Fixture()
  {
    bunny_network_set_group_response(nullptr, nullptr);
    bunny_network_group_destroy(group);
    gl_network.Close(server);
    for (auto &client : clients)
      if (client->address)
	gl_network.Close(client->address);
    gl_network.Poll(0, true);
    network::Communication	com;
    while (gl_network.GetMessage(com))
      {
      }
    writer = &gl_network;
  }
};
static void			distribution(t_bunny_protocol protocol)
{
  Fixture f(protocol);
  CHECK(f.a().send(f.group, "first"));
  f.pump();
  CHECK(f.a().messages.empty() && f.clients[3]->messages.empty() && f.clients[5]->messages.empty());
  for (size_t i : {size_t(1), size_t(2), size_t(4)})
    {
      CHECK(f.clients[i]->messages.size() == 1);
      const auto	&r = f.clients[i]->messages[0];
      CHECK(r.payload == "first" && r.meta.sender == f.a().participant && !r.ciphered);
      CHECK(r.meta.message == f.b().messages[0].meta.message && r.meta.request == f.b().messages[0].meta.request);
    }
  CHECK(f.a().results.size() == 1 && f.a().results[0].status == BGS_ACCEPTED && f.a().results[0].recipients == 3 && f.a().results[0].queued == 3);
  for (auto status : {BGS_QUEUED, BGS_SENT})
    CHECK(std::count_if(f.observations.begin(), f.observations.end(), [&](auto r)
      {
	return (r.status == status);
      }) == 3);
  if (protocol == BP_UDP_RELIABLE)
    CHECK(std::count_if(f.observations.begin(), f.observations.end(), [](auto r)
      {
	return (r.status == BGS_ACKNOWLEDGED);
      }) == 3);
  CHECK(f.a().send(f.group, "encrypted", true));
  f.pump();
  for (size_t i : {size_t(1), size_t(2), size_t(4)})
    CHECK(f.clients[i]->messages.back().ciphered && f.clients[i]->messages.back().payload == "encrypted");
  CHECK(f.a().send(f.group, ""));
  f.pump();
  CHECK(f.b().messages.back().payload.empty());
  const std::string maximum(BUNNY_NETWORK_GROUP_MAX_PAYLOAD, 'x');
  CHECK(f.a().send(f.group, maximum, true));
  f.pump();
  CHECK(f.b().messages.back().payload == maximum);
  CHECK(!f.a().send(f.group, maximum + "x") && errno == EMSGSIZE);
  CHECK(!f.a().send(0, "x") && errno == EINVAL);
  auto			*owned = bunny_network_get_identity(f.a().address);
  CHECK(owned && owned->validated == BIS_IDENTITY_CONFIRMED);
  CHECK(!bunny_network_bind_identity(f.a().address, owned) && errno == EALREADY);
  CHECK(!bunny_network_group_set_member(f.group, f.a().participant, 8) && errno == EINVAL);
}

static void			permissions()
{
  Fixture		f;
  CHECK(f.clients[3]->send(f.group, "outside"));
  f.pump();
  CHECK(f.clients[3]->results.back().status == BGS_REJECTED && f.clients[3]->results.back().errno_code == EACCES);
  CHECK(f.b().messages.empty());
  f.clients[5]->identity.validated = BIS_IDENTITY_CONFIRMED;
  CHECK(f.clients[5]->send(f.group, "unauthenticated"));
  f.pump();
  CHECK(f.clients[5]->results.empty() && f.b().messages.empty());
  CHECK(bunny_network_group_set_member(f.group, f.b().participant, BGR_RECEIVE));
  CHECK(f.b().send(f.group, "receive only"));
  f.pump();
  CHECK(f.b().results.back().status == BGS_REJECTED);
  CHECK(bunny_network_group_set_member(f.group, f.c().participant, BGR_SEND));
  CHECK(f.a().send(f.group, "rights"));
  f.pump();
  CHECK(f.b().messages.size() == 1 && f.c().messages.empty());
  const auto		echo = bunny_network_group_create(true);
  CHECK(echo);
  CHECK(bunny_network_group_set_member(echo, f.a().participant, BGR_SEND | BGR_RECEIVE));
  CHECK(f.a().send(echo, "echo"));
  f.pump();
  CHECK(f.a().messages.size() == 1 && f.a().messages[0].payload == "echo");
  CHECK(bunny_network_group_destroy(echo));
  const auto		next = bunny_network_group_create(false);
  CHECK(next > echo);
  CHECK(bunny_network_group_destroy(next));
  const auto		old = f.b().participant;
  CHECK(bunny_network_unbind_identity(f.b().address));
  CHECK(!bunny_network_group_set_member(f.group, old, BGR_RECEIVE) && errno == EACCES);
  t_bunny_identity	account = f.b().identity;
  auto			*pending = bunny_network_bind_identity(f.b().address, &account);
  CHECK(pending);
  CHECK(pending->validated == BIS_AWAITING_CONFIRMATION && !bunny_network_get_participant(f.b().address));
  CHECK(f.a().send(f.group, "removed"));
  f.pump();
  CHECK(f.b().messages.size() == 1);
}

static void			malformed()
{
  Fixture		f;
  auto			good = f.request(f.a(), "data");
  for (size_t size = 0; size < good.size(); ++size)
    {
      std::vector<char> shortened(good.begin(), good.begin() + size);
      CHECK(f.direct(f.a(), shortened) == BSCH_FAILURE);
    }
  for (size_t offset : {size_t(16), size_t(18), size_t(19), size_t(36)})
    {
      auto		bad = good;
      bad[offset] ^= 0x7f;
      CHECK(f.direct(f.a(), bad) == BSCH_FAILURE);
    }
  auto			extra = good;
  extra.push_back(0);
  CHECK(f.direct(f.a(), extra) == BSCH_FAILURE);
  CHECK(f.a().send(f.group, "valid"));
  f.pump();
  auto			delivery = f.b().messages.back().packet;
  CHECK(f.direct(f.a(), delivery) == BSCH_FAILURE && errno == EACCES);
  for (size_t size = 0; size < delivery.size(); ++size)
    {
      std::vector<char> short_message(delivery.begin(), delivery.begin() + size);
      t_bunny_group_message	view{};
      CHECK(!bunny_network_group_read((t_bunny_standard_command*)short_message.data(), size, &view));
    }
  auto			bad = delivery;
  bad[52] = (char)0xff;
  t_bunny_group_message	view{};
  CHECK(!bunny_network_group_read((t_bunny_standard_command*)bad.data(), bad.size(), &view));
  auto			identity = f.b().identity;
  identity.validated = BIS_AWAITING_CONFIRMATION;
  CHECK(bunny_handle_standard_command(&identity, (t_bunny_standard_command*)delivery.data(), delivery.size(), BH_DJB2, BS_XOR) == BSCH_FAILURE);
}

static void			failures()
{
  Fixture		f;
  CHECK(gl_network.SetLimits(f.b().address, {1, 65536, 1024 * 1024, 65536}));
  t_bunny_clear_standard_command_header	padding{};
  padding.command = BSCT_LAST_STANDARD_COMMAND;
  CHECK(gl_network.SetMessage(f.b().address, (const char*) &padding, sizeof(padding)));
  CHECK(f.direct(f.a(), f.request(f.a(), "partial")) == BSCH_SUCCESS);
  f.pump();
  CHECK(f.b().messages.empty() && f.c().messages.size() == 1);
  CHECK(std::any_of(f.a().results.begin(), f.a().results.end(), [&](auto r)
    {
      return (r.status == BGS_ACCEPTED && r.queued == 2 && r.recipients == 3);
    }));
  CHECK(std::any_of(f.a().results.begin(), f.a().results.end(), [&](auto r)
    {
      return (r.status == BGS_DELIVERY_FAILED && r.recipient == f.b().participant && r.errno_code == ENOBUFS);
    }));
  CHECK(f.direct(f.a(), f.request(f.a(), "cancelled", true)) == BSCH_SUCCESS);
  CHECK(gl_network.Close(f.b().address));
  f.pump();
  CHECK(std::any_of(f.a().results.begin(), f.a().results.end(), [&](auto r)
    {
      return (r.status == BGS_DELIVERY_FAILED && r.recipient == f.b().participant && r.errno_code == ECANCELED);
    }));
  CHECK(!bunny_network_get_participant(f.b().address));
  const auto		before = f.c().messages.size();
  CHECK(f.b().send(f.group, "stale address"));
  f.pump();
  CHECK(f.c().messages.size() == before && !bunny_network_get_identity(f.b().address));
}

static void			failed_reports_and_reentrancy()
{
  Fixture		f;
  CHECK(gl_network.SetLimits(f.a().address, {1, 65536, 1024 * 1024, 65536}));
  t_bunny_clear_standard_command_header	padding{};
  padding.command = BSCT_LAST_STANDARD_COMMAND;
  CHECK(gl_network.SetMessage(f.a().address, (const char*) &padding, sizeof(padding)));
  CHECK(f.direct(f.a(), f.request(f.a(), "report queue full")) == BSCH_SUCCESS);
  CHECK(std::any_of(f.observations.begin(), f.observations.end(), [](auto r)
    {
      return (r.status == BGS_REPORT_FAILED && r.errno_code == ENOBUFS);
    }));
  f.pump();
  f.close_on_accept = true;
  CHECK(f.direct(f.a(), f.request(f.a(), "callback closes group and origin")) == BSCH_SUCCESS);
  f.pump();
  CHECK(!bunny_network_get_identity(f.a().address));
  CHECK(std::any_of(f.observations.begin(), f.observations.end(), [](auto r)
    {
      return (r.status == BGS_REPORT_FAILED && r.errno_code == ECANCELED);
    }));
  CHECK(f.c().messages.size() == 2);
}

static void			destination_timeout()
{
  Fixture		f;
  f.b().paused = true;
  CHECK(f.a().send(f.group, "unresponsive member", true));
  f.pump(2000);
  CHECK(f.c().messages.size() == 1 && f.a().identity.validated == BIS_IDENTITY_CONFIRMED);
  CHECK(std::any_of(f.a().results.begin(), f.a().results.end(), [&](auto r)
    {
      return (r.status == BGS_DELIVERY_FAILED && r.recipient == f.b().participant && r.errno_code == ETIMEDOUT);
    }));
  CHECK(!bunny_network_get_participant(f.b().address));
}

static void			loss_and_limits()
{
  Fixture		f;
#ifndef NDEBUG
  setenv("LIBLAPIN_RUDP_DROP_DATA_SEQ", "2", 1);
  setenv("LIBLAPIN_RUDP_DROP_ACK_SEQ", "2", 1);
#endif
  CHECK(f.a().send(f.group, "lost once", true));
  f.pump(500);
  unsetenv("LIBLAPIN_RUDP_DROP_DATA_SEQ");
  unsetenv("LIBLAPIN_RUDP_DROP_ACK_SEQ");
  CHECK(f.b().messages.size() == 1 && f.c().messages.size() == 1 && f.a().results.size() == 1);
  std::vector<uint64_t>	groups;
  for (int i = 1; i < BUNNY_NETWORK_MAX_GROUPS; ++i)
    {
      auto		group = bunny_network_group_create(false);
      CHECK(group);
      groups.push_back(group);
    }
  CHECK(!bunny_network_group_create(false) && errno == ENOBUFS);
  for (auto group : groups)
    CHECK(bunny_network_group_destroy(group));
}

struct			NullBuffer : std::streambuf
{
  int_type			overflow(int_type c) override
  {
    return (traits_type::not_eof(c));
  }
};
struct			Simulation
{
  NullBuffer		buffer;
  std::ostream		recorder{&buffer};
  t_bunny_window	window{};
  Flashback		world{};
  std::unique_ptr<FlashbackScenario>	scenario;
  Simulation()
  {
    window.buffer.width = 1440;
    window.buffer.height = 900;
    world.window = &window;
    scenario = std::make_unique<FlashbackScenario>(world, recorder);
  }

  void				advance(uint64_t tick)
  {
    while ((hbs::Tick)world.wclock < tick)
      CHECK(scenario->Step());
  }

  void				receive(const Received &packet)
  {
    auto		message = packet.meta;
    message.data = packet.payload.data();
    message.size = packet.payload.size();
    CHECK(scenario->Receive(message));
  }
};
static std::string		event(uint64_t	tick,
				      unsigned	mask)
{
  const auto		data = FlashbackScenario::Encode(tick, mask);
  return (std::string(data.data(), data.size()));
}

static std::string		spawn(uint64_t	tick,
				      unsigned	batch,
				      uint64_t	seed)
{
  const auto		data = FlashbackScenario::EncodeSpawn(tick, batch, seed);
  return (std::string(data.data(), data.size()));
}

static void			flashback_network()
{
  Fixture		f;
  CHECK(bunny_network_group_destroy(f.group));
  f.group = bunny_network_group_create(true);
  CHECK(f.group);
  for (size_t i : {size_t(0), size_t(1), size_t(2)})
    CHECK(bunny_network_group_set_member(f.group, f.clients[i]->participant, BGR_SEND | BGR_RECEIVE));
  CHECK(bunny_network_group_set_member(f.group, f.clients[4]->participant, BGR_RECEIVE));
  Simulation		a, b, c, arbiter;
  Simulation		*worlds[] = {&a, &b, &c, &arbiter};
  const size_t		players[] = {0, 1, 2, 4};
  const std::array<t_bunny_participant_id, 3>	empty{};
  for (auto *w : worlds)
    CHECK(w->scenario->State().owners == empty);
  a.advance(10);
  b.advance(25);
  c.advance(40);
  arbiter.advance(60);
  auto			receive_all = [&](size_t index)
    {
      for (size_t i = 0; i < 4; ++i)
	{
	  const auto		&messages = f.clients[players[i]]->messages;
	  CHECK(messages.size() == index + 1);
	  worlds[i]->receive(messages[index]);
	}
    };
  CHECK(f.a().send(f.group, spawn(0, 0, 111), true));
  f.pump();
  receive_all(0);
  CHECK(f.c().send(f.group, spawn(8, 2, 333), true));
  f.pump();
  receive_all(1);
  CHECK(f.a().send(f.group, event(0, 7), true));
  f.pump();
  receive_all(2);

  // Hold Alice's socket unread. Bob receives his own creation at tick 25.
  const uint64_t	green_seed = 0xfedcba9876543210ULL;
  f.a().paused = true;
  CHECK(f.b().send(f.group, spawn(25, 1, green_seed), true));
  f.pump();
  CHECK(f.a().messages.size() == 3);
  const std::array<t_bunny_participant_id, 3>	all{f.a().participant, f.b().participant, f.c().participant};
  for (size_t i = 1; i < 4; ++i)
    {
      const auto	&messages = f.clients[players[i]]->messages;
      CHECK(messages.size() == 4 && messages[3].meta.sender == f.b().participant);
      worlds[i]->receive(messages[3]);
      if (i == 1)
	CHECK(b.scenario->State().owners[1] == 0);
      worlds[i]->advance(70);
      CHECK(worlds[i]->scenario->State().owners == all);
    }
  a.advance(70);
  const std::array<t_bunny_participant_id, 3>	without_green{all[0], 0, all[2]};
  CHECK(a.scenario->State().owners == without_green);
  // With these seeds, the green batch changes the path of red ball 13.
  const auto		&red = std::as_const(a.world.balls[13]);
  const auto		red_before = red.Now()->position;
  const auto		reference = b.scenario->Checksum();
  CHECK(a.scenario->Checksum() != reference);
  f.a().paused = false;
  f.pump();
  CHECK(f.a().messages.size() == 4);
  a.receive(f.a().messages[3]);
  CHECK((hbs::Tick)a.world.wclock == 70 && a.scenario->State().owners == all);
  const auto		red_after = red.Now()->position;
  CHECK(red_before.x != red_after.x || red_before.y != red_after.y);
  for (auto *w : worlds)
    CHECK(w->scenario->Checksum() == reference);
  const unsigned	colors[] = {RED, GREEN, BLUE};
  for (size_t i = 0; i < a.world.balls.size(); ++i)
    {
      const BallBase	&ball = std::as_const(a.world.balls[i]);
      CHECK(ball.color == colors[i / FlashbackState::BatchSize] && ball.speed.x && ball.speed.y);
    }

  CHECK(f.b().send(f.group, event(5, 3), true));
  f.pump();
  CHECK(f.c().send(f.group, event(5, 5), true));
  f.pump();
  for (size_t i = 0; i < 4; ++i)
    {
      const auto	&messages = f.clients[players[i]]->messages;
      CHECK(messages.size() == 6);
      if (i % 2)
	{
	  worlds[i]->receive(messages[5]);
	  worlds[i]->receive(messages[4]);
	}
      else
	{
	  worlds[i]->receive(messages[4]);
	  worlds[i]->receive(messages[5]);
	}
      worlds[i]->advance(100);
      CHECK(worlds[i]->scenario->Mask() == 5);
    }
  const auto		canonical = a.scenario->Checksum();
  for (auto *w : worlds)
    CHECK(w->scenario->Checksum() == canonical);
  CHECK(f.b().send(f.group, spawn(60, 1, 222), true));
  f.pump();
  receive_all(6);
  for (auto *w : worlds)
    CHECK(w->scenario->Checksum() == canonical);
  a.receive(f.a().messages[3]);
  CHECK(a.scenario->Checksum() == canonical && a.scenario->EventCount() == 7);
  auto			duplicate = f.a().messages[3].meta;
  auto			changed = spawn(25, 1, green_seed ^ (1ULL << 63));
  duplicate.data = changed.data();
  duplicate.size = changed.size();
  CHECK(!a.scenario->Receive(duplicate) && errno == EPROTO);
  CHECK(a.scenario->Checksum() == canonical);
  duplicate.message = 9999;
  duplicate.size -= 1;
  CHECK(!a.scenario->Receive(duplicate) && errno == EPROTO);
  auto			bad_batch = spawn(100, FlashbackState::BatchCount, green_seed);
  duplicate.data = bad_batch.data();
  duplicate.size = bad_batch.size();
  CHECK(!a.scenario->Receive(duplicate) && errno == EPROTO);
  auto			future = event(120, 2);
  t_bunny_group_message	message{f.group, f.a().participant, 1, 10000, future.data(), future.size()};
  for (auto *w : worlds)
    {
      CHECK(w->scenario->Receive(message));
      w->advance(121);
      CHECK(w->scenario->Mask() == 2);
    }
  const uint64_t	later = MAX_HISTORY + 344;
  for (auto *w : worlds)
    {
      w->advance(later);
      CHECK(w->scenario->Oldest() > 0 && w->scenario->EventCount() == 0);
    }
  for (auto *w : worlds)
    CHECK(w->scenario->Checksum() == a.scenario->Checksum());
  const auto		saved = a.scenario->Checksum();
  auto			too_old = event(0, 0);
  message.message = 10001;
  message.data = too_old.data();
  CHECK(!a.scenario->Receive(message) && errno == ERANGE && a.scenario->Checksum() == saved);
  auto			too_far = event(later + MAX_HISTORY * 4ULL + 1, 1);
  message.data = too_far.data();
  CHECK(!a.scenario->Receive(message) && errno == ERANGE);
  // A rewind to the oldest retained tick still restores all three batches
  // after their birth events have left the journal.
  auto			retained = event(a.scenario->Oldest(), 2);
  message.data = retained.data();
  CHECK(a.scenario->Receive(message) && a.scenario->Checksum() == saved);
  CHECK(a.scenario->State().owners == all);
  a.advance(later + 1);
  CHECK(a.scenario->EventCount() == 0);
  auto			bounded = event(later + 10, 1);
  message.data = bounded.data();
  for (uint64_t id = 1; id <= 4096; ++id)
    {
      message.message = 20000 + id;
      CHECK(a.scenario->Receive(message));
    }
  message.message = 30000;
  CHECK(!a.scenario->Receive(message) && errno == ENOBUFS);

  Simulation		idle;
  idle.advance(MAX_HISTORY + 2);
  CHECK(idle.scenario->State().owners == empty && idle.scenario->Oldest() == 2);
}

int				main()
{
  try
    {
      distribution(BP_UDP_RELIABLE);
      std::cout << "PASS: authenticated RUDP fanout, common origin/message IDs, local arbiter and clear/encrypted payloads\n";
      distribution(BP_TCP_SIZED_PLUS_DATA);
      std::cout << "PASS: group commands over framed TCP, empty and maximum payloads\n";
      permissions();
      std::cout << "PASS: outside/unauthenticated peers, directional rights, echo and per-connection account copies\n";
      malformed();
      std::cout << "PASS: malformed/truncated/versioned commands, wrong direction and unauthenticated delivery\n";
      failures();
      std::cout << "PASS: partial queue acceptance, destination cancellation and stale endpoint revocation\n";
      failed_reports_and_reentrancy();
      std::cout << "PASS: report failure remains observable and callbacks may close groups/peers\n";
      destination_timeout();
      std::cout << "PASS: an unresponsive member fails at the deadline while other participants stay connected\n";
      loss_and_limits();
      std::cout << "PASS: RUDP loss/ACK recovery without duplicate relay and bounded group count\n";
      flashback_network();
      std::cout << "PASS: delayed green batch bends a red ball's path on replay; peers agree\n";
    }
  catch (const std::exception & e)
    {
      std::cerr << "FAIL: " << e.what() << '\n';
      return (1);
    }
}
