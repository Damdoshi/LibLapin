// Jason Brillante "Damdoshi"
// Hanged Bunny Studio 2014-2026
// EFRITS SAS 2022-2026
// Pentacle Technologie 2008-2026
//
// Bibliothèque Lapin

#include <arpa/inet.h>
#include <cmath>
#include <algorithm>
#include <cerrno>
#include <cassert>
#include "lapin.h"
#include "private/network/network.hpp"
#include "private/network/reliable_udp.hpp"

static network::Descriptor *pick_descriptor(std::set<network::Descriptor*> &descriptors)
{
  if (descriptors.empty()) return NULL;
  auto it = descriptors.begin();
  size_t index = rand() % descriptors.size();
  while (index--) ++it;
  return *it;
}

double network::Peer::Timeout(void) const
{
  return protocol.timeout > 0 ? protocol.timeout / 1000.0 : 10.0;
}
bool network::Peer::CanSend(size_t bytes, double now)
{
  const double burst = std::max((double)protocol.limits.burst_bytes, (double)bytes);
  if (credit_date == 0) send_credit = burst;
  else send_credit = std::min(burst, send_credit + std::max(0.0, now - credit_date) *
                              protocol.limits.bytes_per_second * rate_scale);
  credit_date = now;
  return send_credit >= bytes;
}
void network::Peer::Consume(size_t bytes) { send_credit -= bytes; }
void network::Peer::ObserveRtt(double sample)
{
  if (sample <= 0) return;
  if (rudp_srtt == 0) { rudp_srtt = sample; rudp_rttvar = sample / 2; }
  else
    {
      rudp_rttvar = 0.75 * rudp_rttvar + 0.25 * std::abs(rudp_srtt - sample);
      rudp_srtt = 0.875 * rudp_srtt + 0.125 * sample;
    }
  rudp_usual_delay = rudp_srtt / 2;
  rudp_rto = std::clamp(rudp_srtt + 4 * rudp_rttvar, 0.03, 2.0);
  rate_scale = std::min(1.0, rate_scale + 0.025);
}
void network::Peer::Finish(size_t charge)
{
  if (charge == 0) return;
  assert(queued_messages && queued_bytes >= charge);
  assert(network->outgoing_messages && network->outgoing_bytes >= charge);
  queued_bytes -= charge;
  --queued_messages;
  network->outgoing_bytes -= charge;
  --network->outgoing_messages;
}
void network::Peer::Fail(int error)
{
  if (failed) return;
  failed = doomed = true;
  network->ForgetGroupParticipant(participant);
  participant = 0;
  if (identity) identity->validated = BIS_IDENTITY_REFUSED;
  for (const auto &request : outqueue)
    {
      network->Notify(info, BWS_FAILED, error, request.status, request.statusdata);
      Finish(request.charge);
    }
  outqueue.clear();
  for (const auto &entry : rudp_pending)
    {
      network->Notify(info, BWS_FAILED, error, entry.second.status, entry.second.statusdata);
      Finish(entry.second.charge);
    }
  rudp_pending.clear();
  rudp_pending_heartbeats.clear();
  for (auto *desc : descriptors)
    for (auto it = desc->outqueue.begin(); it != desc->outqueue.end();)
      if (it->info == info)
        {
          if (!it->reliable_data && !it->control)
            {
              network->Notify(info, BWS_FAILED, error, it->status, it->statusdata);
              Finish(it->charge);
            }
          if (it == desc->outqueue.begin()) desc->wcursor = 0;
          it = desc->outqueue.erase(it);
        }
      else ++it;
}

bool network::Peer::ReliableUdpTick(double now)
{
  if (protocol.protocol != BP_UDP_RELIABLE || failed) return false;
  const double lifetime = Timeout();
  if ((last_message && now - last_message >= lifetime) ||
      (!outqueue.empty() && now - outqueue.front().queued_at >= lifetime))
    { Fail(ETIMEDOUT); return false; }
  for (const auto &entry : rudp_pending)
    if (now - entry.second.queued_at >= lifetime || entry.second.attempts >= RUDP_MAX_ATTEMPTS)
      { Fail(ETIMEDOUT); return false; }
  Descriptor *desc = pick_descriptor(descriptors);
  if (desc == NULL) return false;
  bool queued = false;
  const double heartbeat_delay = std::clamp(lifetime / 3.0, 0.15, 1.0);
  for (auto it = rudp_pending_heartbeats.begin(); it != rudp_pending_heartbeats.end();)
    if (now - it->second >= lifetime) it = rudp_pending_heartbeats.erase(it);
    else ++it;
  if (now - rudp_last_heartbeat >= heartbeat_delay && rudp_pending_heartbeats.empty())
    {
      ReliableUdpHeader hdr{};
      const uint32_t sequence = rudp_next_heartbeat_sequence++;
      hdr.magic = htonl(RUDP_MAGIC); hdr.version = RUDP_VERSION;
      hdr.type = RUDP_HEARTBEAT; hdr.header_size = htons(sizeof(hdr));
      hdr.sequence = htonl(sequence);
      desc->outqueue.emplace_front(info, (const char*)&hdr, sizeof(hdr), nullptr, nullptr);
      desc->outqueue.front().control = true;
      rudp_pending_heartbeats[sequence] = now;
      rudp_last_heartbeat = now;
      queued = true;
    }
  if (!protocol.resend) return queued;
  bool slowed = false;
  for (auto &entry : rudp_pending)
    {
      auto &pending = entry.second;
      double delay = std::min(2.0, std::ldexp(rudp_rto, pending.attempts ? std::min(pending.attempts - 1, 7u) : 0));
      if (pending.queued || !pending.first_send || now - pending.last_send < delay) continue;
      desc->outqueue.emplace_back(info, pending.packet.data(), pending.packet.size(), nullptr, nullptr);
      desc->outqueue.back().reliable_data = true;
      desc->outqueue.back().sequence = pending.sequence;
      pending.queued = true;
      queued = true;
      slowed = true;
    }
  if (slowed) rate_scale = std::max(0.125, rate_scale * 0.5);
  return queued;
}

bool network::Peer::TransfertWriteRequest(void)
{
  Descriptor *desc = pick_descriptor(descriptors);
  if (desc == NULL || desc->connecting || outqueue.empty() || failed) return false;
  auto &request = outqueue.front();
  if (!desc->SetMessage(request.data.data(), request.data.size(), info, protocol,
                         request.wt, request.wtdata, request.status, request.statusdata,
                         request.charge, request.queued_at)) return false;
  outqueue.pop_front();
  return true;
}
