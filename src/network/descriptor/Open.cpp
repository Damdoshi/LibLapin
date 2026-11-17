// Jason Brillante "Damdoshi"
// Hanged Bunny Studio 2014-2024
// EFRITS SAS 2022-2024
// Pentacle Technologie 2008-2024
//
// Bibliothèque Lapin

#include <cstring>
#include <cerrno>
#include <fcntl.h>
#include <arpa/inet.h>
#include "lapin.h"
#include "private/network/network.hpp"
#include "private/network/reliable_udp.hpp"

static bool nonblocking(int fd)
{
  const int flags = fcntl(fd, F_GETFL, 0);
  return flags != -1 && fcntl(fd, F_SETFL, flags | O_NONBLOCK) != -1;
}
network::Info network::Descriptor::Open(const ProtoSpec &specs, uint16_t value,
                                        const std::string &address)
{
  if (active) Close();
  if (specs.protocol < BP_UDP_IMMEDIATE || specs.protocol > BP_TCP_TERMINATED_DATA ||
      specs.size > BUNNY_NETWORK_MAXIMUM_PACKET_SIZE) { errno = EINVAL; return {}; }
  ip = htonl(INADDR_ANY);
  if (!address.empty() && inet_pton(AF_INET, address.c_str(), &ip) != 1)
    { errno = EINVAL; return {}; }
  port = htons(value);
  info = {};
  info.sockaddr.sin_family = AF_INET;
  info.sockaddr.sin_addr.s_addr = ip;
  info.sockaddr.sin_port = port;
  info.socklen = sizeof(info.sockaddr);
  fd = socket(AF_INET, istcp(specs.protocol) ? SOCK_STREAM : SOCK_DGRAM, 0);
  if (fd == -1) return {};
  int yes = 1;
  setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));
  protocol = specs;
  connecting = listening = false;
  auto failure = [this]()
    {
      const int error = errno;
      close(fd); fd = -1; active = false; connecting = listening = false;
      errno = error;
      return Info{};
    };
  if (!nonblocking(fd)) return failure();
  if (address.empty())
    {
      if (bind(fd, (sockaddr*)&info.sockaddr, info.socklen) == -1) return failure();
      if (getsockname(fd, (sockaddr*)&info.sockaddr, &info.socklen) == -1) return failure();
      port = info.sockaddr.sin_port;
    }
  if (istcp(specs.protocol))
    {
      if (address.empty())
        {
          if (listen(fd, SOMAXCONN) == -1) return failure();
          listening = true;
        }
      else if (connect(fd, (sockaddr*)&info.sockaddr, info.socklen) == -1)
        {
          if (errno != EINPROGRESS && errno != EINTR) return failure();
          connecting = true;
          connect_started = bunny_get_time() / 1e9;
        }
      if (protocol.size == 0) protocol.size = BUNNY_NETWORK_MAXIMUM_PACKET_SIZE;
    }
  else
    {
      const size_t maximum = 65507 - (specs.protocol == BP_UDP_RELIABLE ? sizeof(ReliableUdpHeader) : 0);
      if (specs.size > maximum) { errno = EMSGSIZE; return failure(); }
      if (protocol.size == 0) protocol.size = maximum;
    }
  active = true; doomed = false;
  return info;
}
network::Info network::Descriptor::Open(const ProtoSpec &specs, int accepted, Info remote)
{
  if (active) Close();
  if (!nonblocking(accepted)) return {};
  ip = remote.sockaddr.sin_addr.s_addr; port = remote.sockaddr.sin_port;
  info = remote; fd = accepted; protocol = specs;
  active = true; doomed = connecting = listening = false;
  return info;
}
