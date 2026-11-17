// Jason Brillante "Damdoshi"
// Hanged Bunny Studio 2014-2025
// EFRITS SAS 2022-2025
// Pentacle Technologie 2008-2025
//
// Bibliothèque Lapin

#include "lapin_private.h"
#include "private/network/reliable_udp.hpp"
#include <cerrno>
#include <limits>

bool network::Peer::SetMessage(const char *data, size_t len,
                               t_bunny_written wt, void *wtdata,
                               t_bunny_write_status_callback status, void *statusdata)
{
  if (doomed || network == NULL) { errno = ENOTCONN; return false; }
  if (data == NULL && len != 0) { errno = EINVAL; return false; }
  if ((protocol.size && len > protocol.size) || len > UINT32_MAX)
    { errno = EMSGSIZE; return false; }
  size_t charge = len;
  if (protocol.protocol == BP_TCP_FIXED_SIZE) charge = protocol.size;
  else if (protocol.protocol == BP_TCP_SIZED_PLUS_DATA) charge += sizeof(uint32_t);
  else if (protocol.protocol == BP_TCP_TERMINATED_DATA) charge += 1;
  else if (protocol.protocol == BP_UDP_RELIABLE) charge += sizeof(ReliableUdpHeader);
  if (charge == 0) charge = 1;
  const auto &limit = protocol.limits;
  if (queued_messages >= limit.queue_messages || network->outgoing_messages >= 8192 ||
      network->notifications.size() + 3 * (network->outgoing_messages + 1) > 32768 ||
      charge > limit.queue_bytes || queued_bytes > limit.queue_bytes - charge ||
      charge > 16 * 1024 * 1024 || network->outgoing_bytes > 16 * 1024 * 1024 - charge)
    { errno = ENOBUFS; return false; }
  try
    {
      outqueue.emplace_back(data, len, wt, wtdata);
      auto &request = outqueue.back();
      request.status = status;
      request.statusdata = statusdata;
      request.charge = charge;
      request.queued_at = bunny_get_time() / 1e9;
    }
  catch (...) { errno = ENOMEM; return false; }
  queued_bytes += charge;
  ++queued_messages;
  network->outgoing_bytes += charge;
  ++network->outgoing_messages;
  network->Notify(info, BWS_QUEUED, 0, status, statusdata);
  return true;
}
