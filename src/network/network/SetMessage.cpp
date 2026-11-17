// Jason Brillante "Damdoshi"
// Hanged Bunny Studio 2014-2024
// EFRITS SAS 2022-2024
// Pentacle Technologie 2008-2024
//
// Bibliothèque Lapin

#include	"lapin_private.h"

bool		Network::SetMessage(Info		info,
				    const char		*data,
				    size_t		len,
				    t_bunny_written	wt,
				    void		*wtdata,
                                    t_bunny_write_status_callback status, void *statusdata)
{
  auto		it = peers.find(info);

  if (it == peers.end())
    { errno = ENOTCONN; return false; }
  return (it->second.SetMessage(data, len, wt, wtdata, status, statusdata));
}

template <>
bool		Network::SetMessage<std::string>(Info			info,
						 std::string const	&r,
						 t_bunny_written	wt,
						 void			*wtdata)
{
  return (SetMessage(info, r.c_str(), r.size(), wt, wtdata));
}

void Network::Notify(const Info &info, t_bunny_write_status status, int error,
                     t_bunny_write_status_callback callback, void *user_data)
{
  if (callback == NULL || destroying) return;
  notifications.push_back({info, status, error, callback, NULL, user_data});
}
void Network::NotifyWritten(const Info &info, t_bunny_written callback, void *user_data)
{
  if (callback == NULL || destroying) return;
  notifications.push_back({info, BWS_SENT, 0, NULL, callback, user_data});
}
void Network::DispatchNotifications(void)
{
  std::list<network::WriteNotification> ready;
  ready.swap(notifications);
  for (const auto &event : ready)
    if (event.callback) event.callback(event.info, event.status, event.error, event.user_data);
    else if (event.written) event.written(event.info, event.user_data);
}
bool Network::SetLimits(const Info &info, const t_bunny_network_limits &limits)
{
  if (!limits.queue_messages || !limits.queue_bytes || !limits.bytes_per_second || !limits.burst_bytes)
    { errno = EINVAL; return false; }
  bool found = false;
  auto peer = peers.find(info);
  if (peer != peers.end()) { peer->second.protocol.limits = limits; found = true; }
  for (auto &desc : descriptors)
    if (desc.active && desc.info == info)
      {
        desc.protocol.limits = limits;
        for (auto *p : desc.associated_peers) p->protocol.limits = limits;
        found = true;
      }
  if (!found) errno = ENOENT;
  return found;
}
