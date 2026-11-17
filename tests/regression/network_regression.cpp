#include		"lapin_private.h"
#include		"private/network/reliable_udp.hpp"
#include		<arpa/inet.h>
#include		<fcntl.h>
#include		<algorithm>
#include		<iostream>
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
struct			TestNetwork : Network
{
  int				fd(size_t index = 0) const
  {
    return ((int)descriptors[index]);
  }

  size_t			peer_count() const
  {
    return (peers.size());
  }

  bool				cancel_front(const network::Info & info)
  {
    return (peers.at(info).PopWriteRequest());
  }
};
struct			Socket
{
  int			fd;
  explicit Socket(int type) : fd(socket(AF_INET, type | SOCK_NONBLOCK, 0))
  {
    CHECK(fd >= 0);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    CHECK(bind(fd, (sockaddr*) &a, sizeof(a)) == 0);
  }
  ~Socket()
  {
    close(fd);
  }
  sockaddr_in address() const
  {
    sockaddr_in a{};
    socklen_t		n = sizeof(a);
    CHECK(getsockname(fd, (sockaddr*) &a, &n) == 0);
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    return (a);
  }
};
static sockaddr_in address(int fd)
{
  sockaddr_in a{};
  socklen_t		n = sizeof(a);
  CHECK(getsockname(fd, (sockaddr*) &a, &n) == 0);
  a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  return (a);
}

static std::vector<std::string>	drain(Network		&net,
				      std::vector<int>	*errors = nullptr,
				      int		*disconnected = nullptr)
{
  std::vector<std::string>	messages;
  network::Communication	c;
  while (net.GetMessage(c))
    {
      if (c.type == BCT_MESSAGE)
	messages.emplace_back(c.data ? c.data : "", c.size);
      else if (c.type == BCT_NETDISCONNECTED && disconnected)
	++ * disconnected;
      else if (c.type >= BCT_POLL_ERROR && errors)
	errors->push_back(c.errno_code);
    }
  return (messages);
}
struct			Progress
{
  std::vector<t_bunny_write_status>	states;
  std::vector<int>	errors;
};
static void			progress(t_bunny_network_info,
					 t_bunny_write_status	state,
					 int			error,
					 void			*data)
{
  auto			&p = *(Progress*)data;
  p.states.push_back(state);
  p.errors.push_back(error);
}

static void			send_raw(int		fd,
					 sockaddr_in to,
					 const void	*data,
					 size_t		size)
{
  CHECK(sendto(fd, data, size, 0, (sockaddr*) &to, sizeof(to)) == (ssize_t)size);
}

static void			rudp(int	fd,
				     sockaddr_in to,
				     uint32_t	seq,
				     uint8_t	type = network::RUDP_DATA,
				     uint32_t	ack = 0)
{
  network::ReliableUdpHeader	h{};
  h.magic = htonl(network::RUDP_MAGIC);
  h.version = 1;
  h.type = type;
  h.header_size = htons(sizeof(h));
  h.sequence = htonl(seq);
  h.acknowledge = htonl(ack);
  h.payload_size = htonl(type == network::RUDP_DATA ? 1 : 0);
  std::vector<char> bytes(sizeof(h) + (type == network::RUDP_DATA ? 1 : 0));
  memcpy(bytes.data(), &h, sizeof(h));
  if (type == network::RUDP_DATA)
    bytes.back() = 'X';
  send_raw(fd, to, bytes.data(), bytes.size());
}

static void			udp_validation()
{
  TestNetwork		net;
  CHECK(net.Open({true, BP_UDP_IMMEDIATE, 4, 0, 3000, false}, 0, ""));
  CHECK(fcntl(net.fd(), F_GETFL) & O_NONBLOCK);
  Socket sender(SOCK_DGRAM);
  auto			to = address(net.fd());
  send_raw(sender.fd, to, "oversized", 9);
  net.Poll(0, true);
  std::vector<int>	errors;
  CHECK(drain(net, &errors).empty());
  CHECK(errors == std::vector<int>{EMSGSIZE});
  send_raw(sender.fd, to, "good", 4);
  net.Poll(0, true);
  CHECK(drain(net) == std::vector<std::string>{"good"});
  send_raw(sender.fd, to, "", 0);
  net.Poll(0, true);
  auto			empty = drain(net);
  CHECK(empty.size() == 1 && empty[0].empty());
}

static void			tcp_modes()
{
  Socket listener(SOCK_STREAM);
  CHECK(listen(listener.fd, 4) == 0);
  auto			to = listener.address();
  TestNetwork		net;
  auto peer = net.Open({true, BP_TCP_IMMEDIATE, 64, 0, 3000, false}, ntohs(to.sin_port), "127.0.0.1");
  CHECK(peer);
  Progress		p;
  CHECK(net.SetMessage(peer, "ABC", 3, nullptr, nullptr, progress, &p));
  CHECK(net.GetSendingPacketCount() == 1);
  for (int i = 0; i < 100 && net.GetSendingPacketCount(); ++i)
    net.Poll(0, true);
  CHECK(fcntl(net.fd(), F_GETFL) & O_NONBLOCK);
  int			other = accept(listener.fd, nullptr, nullptr);
  CHECK(other >= 0);
  char			bytes[64];
  auto			n = recv(other, bytes, sizeof(bytes), MSG_DONTWAIT);
  CHECK(n == 3 && std::string(bytes, n) == "ABC");
  CHECK((p.states == std::vector<t_bunny_write_status>{BWS_QUEUED, BWS_SENT}));
  close(other);
  // Also check the nonblocking flag on accepted endpoints.
  TestNetwork		server, client;
  auto			local = server.Open({true, BP_TCP_SIZED_PLUS_DATA, 3, 0, 3000, false}, 0, "");
  CHECK(local);
  auto remote = client.Open({true, BP_TCP_SIZED_PLUS_DATA, 3, 0, 3000, false}, ntohs(local.sockaddr.sin_port), "127.0.0.1");
  CHECK(remote);
  CHECK(client.SetMessage(remote, "hey", 3));
  std::vector<std::string>	received;
  for (int i = 0; i < 100 && received.empty(); ++i)
    {
      client.Poll(0, true);
      server.Poll(0, true);
      received = drain(server);
    }
  CHECK(received == std::vector<std::string>{"hey"});
  CHECK(fcntl(server.fd(1), F_GETFL) & O_NONBLOCK);
}

static void			queue_and_pacing()
{
  Socket receiver(SOCK_DGRAM);
  TestNetwork		net;
  auto			to = receiver.address();
  auto peer = net.Open({true, BP_UDP_IMMEDIATE, 10, 0, 3000, false}, ntohs(to.sin_port), "127.0.0.1");
  CHECK(peer);
  CHECK(net.SetLimits(peer, {3, 30, 100, 10}));
  Progress		p[3];
  CHECK(!net.SetMessage(peer, "12345678901", 11));
  CHECK(errno == EMSGSIZE);
  for (auto &status : p)
    CHECK(net.SetMessage(peer, "0123456789", 10, nullptr, nullptr, progress, &status));
  CHECK(!net.SetMessage(peer, "x", 1));
  CHECK(errno == ENOBUFS);
  CHECK(net.GetSendingPacketCount() == 3);
  for (int i = 0; i < 10; ++i)
    net.Poll(0, true);
  CHECK(net.GetSendingPacketCount() == 2);
  date += 0.101;
  net.Poll(0, true);
  CHECK(net.GetSendingPacketCount() == 1);
  date += 0.101;
  net.Poll(0, true);
  CHECK(net.GetSendingPacketCount() == 0);
  for (auto &status : p)
    CHECK((status.states == std::vector<t_bunny_write_status>{BWS_QUEUED, BWS_SENT}));
  Progress		removed;
  CHECK(net.SetMessage(peer, "x", 1, nullptr, nullptr, progress, &removed));
  CHECK(net.cancel_front(peer));
  net.Poll(0, true);
  CHECK(net.GetSendingPacketCount() == 0);
  CHECK((removed.states == std::vector<t_bunny_write_status>{BWS_QUEUED, BWS_FAILED}));
  Progress		cancelled;
  CHECK(net.SetMessage(peer, "x", 1, nullptr, nullptr, progress, &cancelled));
  CHECK(net.Close(peer));
  net.Poll(0, true);
  CHECK(net.GetSendingPacketCount() == 0);
  CHECK((cancelled.states == std::vector<t_bunny_write_status>{BWS_QUEUED, BWS_FAILED}));
  CHECK(cancelled.errors.back() == ECANCELED);
}

static void			graceful_drain()
{
  Socket receiver(SOCK_DGRAM);
  TestNetwork		net;
  auto			to = receiver.address();
  auto peer = net.Open({true, BP_UDP_IMMEDIATE, 10, 0, 3000, false}, ntohs(to.sin_port), "127.0.0.1");
  CHECK(peer);
  CHECK(net.SetLimits(peer, {3, 30, 100, 10}));
  Progress		p[2];
  for (auto &status : p)
    CHECK(net.SetMessage(peer, "0123456789", 10, nullptr, nullptr, progress, &status));
  CHECK(net.Doom(peer));
  net.Poll(0, true);
  CHECK(net.GetSendingPacketCount() == 1);
  date += 0.101;
  net.Poll(0, true);
  CHECK(net.GetSendingPacketCount() == 0);
  for (auto &status : p)
    CHECK((status.states == std::vector<t_bunny_write_status>{BWS_QUEUED, BWS_SENT}));
}

static void			reliable_loss()
{
  TestNetwork		a, b;
  auto			local = b.Open({true, BP_UDP_RELIABLE, 16, 0, 3000, true}, 0, "");
  CHECK(local);
  auto peer = a.Open({true, BP_UDP_RELIABLE, 16, 0, 3000, true}, ntohs(local.sockaddr.sin_port), "127.0.0.1");
  CHECK(peer);
  Progress		p;
  setenv("LIBLAPIN_RUDP_DROP_DATA_SEQ", "0", 1);
  CHECK(a.SetMessage(peer, "hello", 5, nullptr, nullptr, progress, &p));
  CHECK(a.Doom(peer));
  int			received = 0;
  for (int i = 0; i < 150 && a.GetSendingPacketCount(); ++i)
    {
      date += 0.01;
      a.Poll(0, true);
      b.Poll(0, true);
      received += drain(b).size();
      drain(a);
    }
  unsetenv("LIBLAPIN_RUDP_DROP_DATA_SEQ");
  CHECK(received == 1);
  CHECK(a.GetSendingPacketCount() == 0);
  CHECK((p.states == std::vector<t_bunny_write_status>{BWS_QUEUED, BWS_SENT, BWS_ACKNOWLEDGED}));
}

static void			raw_retransmission()
{
  Socket receiver(SOCK_DGRAM);
  TestNetwork		net;
  auto			to = receiver.address();
  auto peer = net.Open({true, BP_UDP_RELIABLE, 1, 0, 3000, true}, ntohs(to.sin_port), "127.0.0.1");
  CHECK(peer);
  Progress		p;
  CHECK(net.SetMessage(peer, "x", 1, nullptr, nullptr, progress, &p));
  int			copies = 0;
  for (int i = 0; i < 150 && net.GetSendingPacketCount(); ++i)
    {
      date += 0.01;
      net.Poll(0, true);
      drain(net);
      char		bytes[128];
      sockaddr_in from{};
      socklen_t		n = sizeof(from);
      ssize_t		length;
      while ((length = recvfrom(receiver.fd, bytes, sizeof(bytes), 0, (sockaddr*) &from, &n)) >= 0)
	{
	  CHECK((size_t)length >= sizeof(network::ReliableUdpHeader));
	  network::ReliableUdpHeader	header;
	  memcpy(&header, bytes, sizeof(header));
	  if (header.type == network::RUDP_DATA)
	    {
	      CHECK(ntohl(header.sequence) == 0);
	      ++copies;
	      if (copies >= 2)
		rudp(receiver.fd, from, 0, network::RUDP_ACK, 0);
	    }
	  else if (header.type == network::RUDP_HEARTBEAT)
	    rudp(receiver.fd, from, 0, network::RUDP_HEARTBEAT_RESPONSE, ntohl(header.sequence));
	  n = sizeof(from);
	}
    }
  CHECK(copies == 2);
  CHECK(net.GetSendingPacketCount() == 0);
  CHECK((p.states == std::vector<t_bunny_write_status>{BWS_QUEUED, BWS_SENT, BWS_ACKNOWLEDGED}));
}

static void			sequence_window()
{
  TestNetwork		net;
  CHECK(net.Open({true, BP_UDP_RELIABLE, 1, 0, 10000, true}, 0, ""));
  Socket sender(SOCK_DGRAM);
  auto			to = address(net.fd());
  rudp(sender.fd, to, 0);
  net.Poll(0, true);
  CHECK(drain(net).size() == 1);
  for (uint32_t seq = 1; seq <= 4096; ++seq)
    {
      rudp(sender.fd, to, seq);
      net.Poll(0, true);
      CHECK(drain(net).size() == 1);
    }
  rudp(sender.fd, to, 0);
  net.Poll(0, true);
  CHECK(drain(net).empty());
  for (uint32_t seq : {4098u, 4097u})
    {
      rudp(sender.fd, to, seq);
      net.Poll(0, true);
      CHECK(drain(net).size() == 1);
    }
  rudp(sender.fd, to, 4097);
  net.Poll(0, true);
  CHECK(drain(net).empty());
  Socket wrapped(SOCK_DGRAM);
  for (uint32_t seq : {UINT32_MAX - 1, UINT32_MAX, 0u, 1u})
    {
      rudp(wrapped.fd, to, seq);
      net.Poll(0, true);
      CHECK(drain(net).size() == 1);
    }
  rudp(wrapped.fd, to, UINT32_MAX);
  net.Poll(0, true);
  CHECK(drain(net).empty());
}

static void			sender_window_span()
{
  Socket receiver(SOCK_DGRAM);
  TestNetwork		net;
  auto			to = receiver.address();
  auto peer = net.Open({true, BP_UDP_RELIABLE, 1, 0, 100000, true}, ntohs(to.sin_port), "127.0.0.1");
  CHECK(peer);
  CHECK(net.SetLimits(peer, {8192, 16 * 1024 * 1024, 1024 * 1024, 1024 * 1024}));
  for (int i = 0; i < 4097; ++i)
    CHECK(net.SetMessage(peer, "x", 1));
  uint32_t		highest = 0;
  sockaddr_in source{};
  auto			pump = [&]()
    {
      net.Poll(0, true);
      drain(net);
      char		bytes[128];
      socklen_t		n = sizeof(source);
      ssize_t		length;
      while ((length = recvfrom(receiver.fd, bytes, sizeof(bytes), 0, (sockaddr*) &source, &n)) >= 0)
	{
	  CHECK((size_t)length >= sizeof(network::ReliableUdpHeader));
	  network::ReliableUdpHeader	header;
	  memcpy(&header, bytes, sizeof(header));
	  uint32_t		seq = ntohl(header.sequence);
	  if (header.type == network::RUDP_DATA)
	    {
	      highest = std::max(highest, seq);
	      if (seq)
		rudp(receiver.fd, source, 0, network::RUDP_ACK, seq);
	    }
	  n = sizeof(source);
	}
    };
  for (int i = 0; i < 14000 && net.GetSendingPacketCount() > 2; ++i)
    pump();
  for (int i = 0; i < 20; ++i)
    pump();
  CHECK(highest == 4095);
  CHECK(net.GetSendingPacketCount() == 2);
  rudp(receiver.fd, source, 0, network::RUDP_ACK, 0);
  for (int i = 0; i < 40 && net.GetSendingPacketCount(); ++i)
    pump();
  CHECK(highest == 4096);
  CHECK(net.GetSendingPacketCount() == 0);
}

static void			terminal_timeout()
{
  Socket silent(SOCK_DGRAM);
  TestNetwork		net;
  auto			to = silent.address();
  auto peer = net.Open({true, BP_UDP_RELIABLE, 1, 0, 300, true}, ntohs(to.sin_port), "127.0.0.1");
  CHECK(peer);
  Progress		p;
  CHECK(net.SetMessage(peer, "x", 1, nullptr, nullptr, progress, &p));
  int			disconnected = 0;
  for (int i = 0; i < 60 && (!p.states.size() || p.states.back() != BWS_FAILED); ++i)
    {
      date += 0.01;
      net.Poll(0, true);
      drain(net, nullptr, &disconnected);
      char		bytes[1024];
      sockaddr_in from{};
      socklen_t		n = sizeof(from);
      ssize_t		len;
      while ((len = recvfrom(silent.fd, bytes, sizeof(bytes), 0, (sockaddr*) &from, &n)) >= 0)
	{
	  if ((size_t)len >= sizeof(network::ReliableUdpHeader))
	    {
	      auto		*h = (network::ReliableUdpHeader*)bytes;
	      if (h->type == network::RUDP_HEARTBEAT)
		rudp(silent.fd, from, 0, network::RUDP_HEARTBEAT_RESPONSE, ntohl(h->sequence));
	    }
	  n = sizeof(from);
	}
    }
  CHECK(p.states.back() == BWS_FAILED);
  CHECK(p.errors.back() == ETIMEDOUT);
  CHECK(std::count(p.states.begin(), p.states.end(), BWS_SENT) == 1);
  CHECK(net.GetSendingPacketCount() == 0);
  CHECK(disconnected == 1);
}

static void			refused_connect()
{
  uint16_t		port;
  {Socket unused(SOCK_STREAM); port = ntohs(unused.address().sin_port); }
  TestNetwork		net;
  auto			peer = net.Open({true, BP_TCP_IMMEDIATE, 64, 0, 100, true}, port, "127.0.0.1");
  if (!peer)
    {
      CHECK(errno == ECONNREFUSED);
      return;
    }
  Progress		p;
  CHECK(net.SetMessage(peer, "x", 1, nullptr, nullptr, progress, &p));
  for (int i = 0; i < 100 && net.GetSendingPacketCount(); ++i)
    net.Poll(0, true);
  CHECK(net.GetSendingPacketCount() == 0);
  CHECK(p.states.back() == BWS_FAILED);
  CHECK(p.errors.back() == ECONNREFUSED);
}

int				main()
{
  try
    {
      udp_validation();
      std::cout << "PASS: nonblocking UDP, oversized rejection and empty datagrams\n";
      tcp_modes();
      std::cout << "PASS: async TCP, accepted descriptors, immediate and sized framing\n";
      queue_and_pacing();
      std::cout << "PASS: bounded queues, complete outbox count, pacing and cancellation\n";
      graceful_drain();
      std::cout << "PASS: graceful close drains all accepted application requests\n";
      reliable_loss();
      std::cout << "PASS: reliable retransmission and progress notifications\n";
      raw_retransmission();
      std::cout << "PASS: lost ACK repaired without private test hooks\n";
      sequence_window();
      std::cout << "PASS: old duplicates, reordering and sequence wraparound\n";
      sender_window_span();
      std::cout << "PASS: sender cannot outrun an unacknowledged sequence beyond the receive window\n";
      terminal_timeout();
      std::cout << "PASS: terminal delivery failure despite heartbeat responses\n";
      refused_connect();
      std::cout << "PASS: asynchronous connection refusal reports failure\n";
    }
  catch (const std::exception & error)
    {
      std::cerr << "FAIL: " << error.what() << '\n';
      return (1);
    }
}
