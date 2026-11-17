// Jason Brillante "Damdoshi"
// Hanged Bunny Studio 2014-2025
// EFRITS SAS 2022-2025
// Pentacle Technologie 2008-2025
//
// Bibliothèque Lapin

#include <cerrno>
#include <algorithm>
#include <climits>
#include "lapin_private.h"

double Network::Poll(double timeout, bool return_asap)
{
  auto monotonic = []()
    {
      timespec time;
      clock_gettime(CLOCK_MONOTONIC, &time);
      return time.tv_sec + time.tv_nsec / 1e9;
    };
  auto poll_error = [](Descriptor &desc, int error)
    {
      desc.inqueue.emplace_back(BCT_POLL_ERROR, error);
      desc.inqueue.back().info = desc.info;
    };
  double remaining = std::max(0.0, timeout / 1000.0);
  const double deadline = monotonic() + remaining;
  do
    {
      MoveWriteRequest();
      remaining = std::max(0.0, deadline - monotonic());
      int wait = (int)std::min((double)INT_MAX, remaining * 1000);
      // Wake periodically for pacing, heartbeats and delivery/connect deadlines.
      if (!peers.empty()) wait = std::min(wait, 10);
      int ready = poll(pollfd, nbr, wait);
      if (ready == -1)
        {
          if (errno == EINTR)
            { remaining = std::max(0.0, deadline - monotonic()); continue; }
          DispatchNotifications();
          return nan("");
        }
      for (size_t index = 0; index < nbr && ready > 0; ++index)
        {
          Descriptor &desc = descriptors[index];
          const short events = pollfd[index].revents;
          if (!events) continue;
          --ready;
          if (events & POLLNVAL)
            { poll_error(desc, EBADF); desc.Close(EBADF); continue; }
          if (desc.connecting && (events & (POLLOUT | POLLERR | POLLHUP)))
            {
              int error = 0;
              socklen_t size = sizeof(error);
              if (getsockopt(desc.fd, SOL_SOCKET, SO_ERROR, &error, &size) == -1)
                error = errno;
              if (error)
                {
                  desc.inqueue.emplace_back(BCT_SENDTO_ERROR, error);
                  desc.inqueue.back().info = desc.info;
                  desc.Close(error);
                  continue;
                }
              desc.connecting = false;
              desc.inqueue.emplace_back(desc.info, true);
              desc.ArmWrite(bunny_get_time() / 1e9);
            }
          if (desc.active && (events & POLLIN))
            {
              if (desc.listening) desc.Accept(nbr, NBRCELL(pollfd));
              else if (!desc.Read()) desc.Doom();
            }
          if (desc.active && (events & POLLOUT))
            if (!desc.Write()) desc.Doom();
          if (desc.active && (events & POLLERR))
            {
              int error = 0;
              socklen_t size = sizeof(error);
              if (getsockopt(desc.fd, SOL_SOCKET, SO_ERROR, &error, &size) == -1)
                error = errno;
              poll_error(desc, error ? error : EIO);
              desc.Close(error ? error : EIO);
            }
          // POLLIN + HUP can still contain several complete application frames.
          if (desc.active && (events & POLLHUP) && !(events & POLLIN))
            {
              desc.inqueue.emplace_back(desc.info, false);
              desc.Close(ECONNRESET);
            }
          if (desc.IsDoomed() && !desc.GetReceivedPacketCount() && !desc.GetSendingPacketCount())
            {
              bool pending = false;
              for (const auto *peer : desc.associated_peers)
                pending = pending || peer->queued_messages != 0;
              if (!pending) Close(desc.info);
            }
        }
      remaining = std::max(0.0, deadline - monotonic());
    }
  while (!return_asap && remaining > 0);

  for (auto it = peers.begin(); it != peers.end();)
    if (it->second.doomed && it->second.queued_messages == 0)
      {
        auto &peer = it->second;
        if (peer.protocol.protocol == BP_UDP_RELIABLE && !peer.descriptors.empty())
          (*peer.descriptors.begin())->inqueue.emplace_back(it->first, false);
        peer.Close();
        it = peers.erase(it);
      }
    else ++it;
  DispatchNotifications();
  return remaining;
}

double Network::operator()(double timeout, bool return_asap)
{
  return Poll(timeout, return_asap);
}
