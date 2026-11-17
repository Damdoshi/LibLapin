// Jason Brillante "Damdoshi"
// Hanged Bunny Studio 2014-2026
// EFRITS SAS 2022-2026
// Pentacle Technologie 2008-2026
//
// Bibliothèque Lapin

#include	<limits.h>
#include	<arpa/inet.h>
#include	"lapin.h"
#include	"private/network/network.hpp"
#include	"private/network/reliable_udp.hpp"

bool network::Descriptor::SetMessage(const char *data, size_t len,
                                     const Info &info, const ProtoSpec &specs,
                                     t_bunny_written wt, void *wtdata,
                                     t_bunny_write_status_callback status, void *statusdata,
                                     size_t charge, double queued_at)
{
  if (len > specs.size && specs.size != 0)
    return (false);
  try {
    if (specs.protocol == BP_UDP_RELIABLE)
      {
	auto it = network->peers.find(info);

	if (it == network->peers.end())
	  return (false);
	if (len > UINT32_MAX)
	  return (false);

	Peer &peer = it->second;
	if (peer.rudp_pending.size() >= RUDP_SEND_WINDOW)
	  return (false);
        for (const auto &old : peer.rudp_pending)
          if ((uint32_t)(peer.rudp_next_sequence - old.first) >= RUDP_DELIVERED_HISTORY)
            return false;
	const uint32_t sequence = peer.rudp_next_sequence++;
	const size_t total = sizeof(ReliableUdpHeader) + len;
	Peer::ReliableUdpPending pending;

	pending.sequence = sequence;
	pending.packet.resize(total);
        pending.queued_at = queued_at;
        pending.queued = true;
        pending.status = status;
        pending.statusdata = statusdata;
        pending.charge = charge;
	pending.wt = wt;
	pending.wtdata = wtdata;

	ReliableUdpHeader *hdr = (ReliableUdpHeader*)pending.packet.data();
	memset(hdr, 0, sizeof(*hdr));
	hdr->magic = htonl(RUDP_MAGIC);
	hdr->version = RUDP_VERSION;
	hdr->type = RUDP_DATA;
	hdr->header_size = htons((uint16_t)sizeof(ReliableUdpHeader));
	hdr->sequence = htonl(sequence);
	hdr->acknowledge = 0;
	hdr->payload_size = htonl((uint32_t)len);
	if (len)
	  memcpy(&pending.packet[sizeof(ReliableUdpHeader)], data, len);

        peer.rudp_pending.emplace(sequence, std::move(pending));
        try
          { outqueue.emplace_back(info, peer.rudp_pending.at(sequence).packet.data(), total, nullptr, nullptr); }
        catch (...) { peer.rudp_pending.erase(sequence); throw; }
        outqueue.back().reliable_data = true;
        outqueue.back().sequence = sequence;
      }
    else if (specs.protocol == BP_UDP_IMMEDIATE || specs.protocol == BP_TCP_IMMEDIATE)
      outqueue.emplace_back(info, data, len, wt, wtdata);
    else if (specs.protocol == BP_TCP_FIXED_SIZE)
      {
	if (specs.size == len)
	  outqueue.emplace_back(info, data, len, wt, wtdata);
	else
	  {
	    outqueue.emplace_back(info, specs.size, wt, wtdata);
	    if (len)
	      memcpy(outqueue.back().data, data, len);
	    memset(&outqueue.back().data[len], 0, specs.size - len);
	  }
      }
    else if (specs.protocol == BP_TCP_SIZED_PLUS_DATA)
      {
	struct size_plus_data *spd = NULL;

	if (len > UINT32_MAX)
	  return (false);
	outqueue.emplace_back(info, len + sizeof(spd->size), wt, wtdata);
	spd = (struct size_plus_data*)outqueue.back().data;
	spd->size = htonl((uint32_t)len);
	if (len)
	  memcpy(spd->data, data, len);
      }
    else // BP_TCP_TERMINATED_DATA
      {
	outqueue.emplace_back(info, len + sizeof(specs.terminator), wt, wtdata);
	if (len)
	  memcpy(outqueue.back().data, data, len);
	memcpy(&outqueue.back().data[len], &specs.terminator, sizeof(specs.terminator));
      }
    if (specs.protocol != BP_UDP_RELIABLE)
      {
        outqueue.back().status = status;
        outqueue.back().statusdata = statusdata;
        outqueue.back().charge = charge;
      }
    pollfd->events |= POLLOUT;
  } catch (...) {
    return (false);
  }
  return (true);
}
