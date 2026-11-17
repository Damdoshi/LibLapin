// Jason Brillante "Damdoshi"
// Hanged Bunny Studio 2014-2026
// EFRITS SAS 2022-2026
// Pentacle Technologie 2008-2026
//
// Bibliothèque Lapin

#include "lapin_private.h"
#include "private/network/reliable_udp.hpp"

void Network::MoveWriteRequest(void)
{
  const double now = bunny_get_time() / 1e9;
  for (auto &desc : descriptors)
    if (desc.active && desc.doomed && desc.inqueue.empty() && desc.outqueue.empty())
      {
        bool pending = false;
        for (const auto *peer : desc.associated_peers)
          pending = pending || peer->queued_messages != 0;
        if (!pending) desc.Close();
      }
  for (auto &desc : descriptors)
    if (desc.active && desc.connecting && now - desc.connect_started >=
        (desc.protocol.timeout > 0 ? desc.protocol.timeout / 1000.0 : 10.0))
      {
        desc.inqueue.emplace_back(BCT_SENDTO_ERROR, ETIMEDOUT);
        desc.inqueue.back().info = desc.info;
        desc.Close(ETIMEDOUT);
      }
  for (auto &entry : peers)
    {
      auto &peer = entry.second;
      if (peer.failed) continue;
      if (peer.protocol.protocol == BP_UDP_RELIABLE)
        {
          peer.ReliableUdpTick(now);
          while (!peer.failed && !peer.outqueue.empty() &&
                 peer.rudp_pending.size() < network::RUDP_SEND_WINDOW)
            if (!peer.TransfertWriteRequest()) break;
        }
      else if (!peer.outqueue.empty())
        {
          bool sending = false;
          for (auto *desc : peer.descriptors)
            if (desc->IsWritingFor(peer.info)) { sending = true; break; }
          if (!sending) peer.TransfertWriteRequest();
        }
    }
  for (auto &desc : descriptors) desc.ArmWrite(now);
}
