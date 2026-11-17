// Jason Brillante "Damdoshi"
// Hanged Bunny Studio 2014-2024
// EFRITS SAS 2022-2024
// Pentacle Technologie 2008-2024
//
// Bibliothèque Lapin

#include <cerrno>
#include <algorithm>
#include <poll.h>
#include <sys/socket.h>
#include "lapin.h"
#include "private/network/network.hpp"

void network::Descriptor::ArmWrite(double now)
{
  if (!active) return;
  if (connecting) { pollfd->events |= POLLOUT; return; }
  if (outqueue.empty()) { pollfd->events &= ~POLLOUT; return; }
  const auto &next = outqueue.front();
  auto peer = network->peers.find(next.info);
  const size_t cost = istcp(protocol) ? 1 : std::max<size_t>(1, next.size);
  if (next.control || peer == network->peers.end() || peer->second.CanSend(cost, now))
    pollfd->events |= POLLOUT;
  else pollfd->events &= ~POLLOUT;
}
bool network::Descriptor::Write(void)
{
  if (outqueue.empty() || connecting) return true;
  auto &next = outqueue.front();
  auto found = network->peers.find(next.info);
  Peer *peer = found == network->peers.end() ? NULL : &found->second;
  size_t remaining = next.size - wcursor;
  const double now = bunny_get_time() / 1e9;
  size_t cost = istcp(protocol) ? 1 : std::max<size_t>(1, remaining);
  if (!next.control && peer)
    {
      if (!peer->CanSend(cost, now)) { pollfd->events &= ~POLLOUT; return true; }
      if (istcp(protocol)) remaining = std::min(remaining, (size_t)peer->send_credit);
    }
  const char *data = next.size ? &next.data[wcursor] : "";
  int flags = 0;
#ifdef MSG_NOSIGNAL
  flags |= MSG_NOSIGNAL;
#endif
  const ssize_t result = istcp(protocol) ? send(fd, data, remaining, flags) :
    sendto(fd, data, remaining, flags, (const sockaddr*)&next.info.sockaddr, next.info.socklen);
  if (result == -1)
    {
      if (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK) return true;
      const int error = errno;
      inqueue.emplace_back(BCT_SENDTO_ERROR, error);
      inqueue.back().info = next.info;
      if (peer) peer->Fail(error);
      if (istcp(protocol)) Close(error);
      return !istcp(protocol);
    }
  if (peer && !next.control) peer->Consume(std::max<ssize_t>(1, result));
  wcursor += result;
  if (wcursor == next.size)
    {
      if (next.reliable_data && peer)
        {
          auto pending = peer->rudp_pending.find(next.sequence);
          if (pending != peer->rudp_pending.end())
            {
              auto &request = pending->second;
              if (!request.first_send) request.first_send = now;
              request.last_send = now;
              ++request.attempts;
              request.queued = false;
              if (!request.sent_notified)
                {
                  request.sent_notified = true;
                  network->Notify(next.info, BWS_SENT, 0, request.status, request.statusdata);
                }
            }
        }
      else if (!next.control)
        {
          if (peer) peer->Finish(next.charge);
          network->Notify(next.info, BWS_SENT, 0, next.status, next.statusdata);
          network->NotifyWritten(next.info, next.wt, next.wtdata);
        }
      outqueue.pop_front();
      wcursor = 0;
    }
  ArmWrite(now);
  return true;
}
