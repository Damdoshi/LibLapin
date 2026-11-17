// LibLapin authenticated group relay. Uses the existing standard commands and transport.
#include		"lapin_private.h"
#include		"private/network/authentication.hpp"
#include		"private/network/group.hpp"
#include		<algorithm>
#include		<climits>
#include		<limits>
#include		<vector>

namespace
{
  constexpr size_t		prefix = sizeof(t_bunny_ciphered_standard_command_header);
  constexpr size_t		request_size = 40,
				message_size = 56,
				result_size = 76;
  static_assert(prefix == 16, "The standard command wire header must be 16 bytes");

  void				put(char	*p,
				    uint64_t	value,
				    size_t	count)
  {
    while (count)
      {
	p[--count] = (char)value;
	value >>= 8;
      }
  }

  uint64_t			get(const char	*p,
				    size_t	count)
  {
    uint64_t		value = 0;

    for (size_t i = 0; i < count; ++i)
      value = (value << 8) | (uint8_t)p[i];
    return (value);
  }

  std::vector<char>		packet(unsigned	command,
				       size_t	size)
  {
    std::vector<char>	bytes(size, 0);
    auto		&header = *(t_bunny_standard_command*)bytes.data();

    header.command = command;
    header.declared_sending_date = (float)(bunny_get_time() / 1e9);
    bytes[prefix] = 'L';
    bytes[prefix + 1] = 'G';
    bytes[prefix + 2] = 1;
    return (bytes);
  }

  bool				layout(const t_bunny_standard_command	*command,
				       size_t				size,
				       unsigned				type,
				       size_t				minimum)
  {
    if (!command || size < minimum || size > BUNNY_NETWORK_GROUP_MAX_PACKET_SIZE)
      {
	errno = EINVAL;
	return (false);
      }
    const auto		*p = (const unsigned char*)command + prefix;
    if (command->ciphered || command->command != type ||
	p[0] != 'L' || p[1] != 'G' || p[2] != 1 || p[3] != 0)
      {
	errno = EPROTO;
	return (false);
      }
    return (true);
  }

  bool				seal(std::vector<char>		&bytes,
				     t_bunny_identity		&identity,
				     bool			ciphered,
				     t_bunny_hash_algorithm	hash,
				     t_bunny_ciphering		cipher)
  {
    return (!ciphered ||
	    bunny_cipher_standard_command(&identity,
					  (t_bunny_standard_command*)bytes.data(),
					  bytes.size(),
					  hash,
					  cipher));
  }

  uint64_t			take_id(uint64_t &next)
  {
    if (next == 0)
      {
	errno = EOVERFLOW;
	return (0);
      }
    const auto		value = next++;
    return (value);
  }

  network::Info			info(t_bunny_network_info value)
  {
    return (network::Info(value.sockaddr, value.socklen));
  }

  int				fail(int error)
  {
    errno = error;
    return (BSCH_FAILURE);
  }
}

t_bunny_identity		*Network::BindIdentity(const Info		&address,
						       const t_bunny_identity	&account)
{
  auto			found = peers.find(address);
  if (found == peers.end() || found->second.doomed || found->second.failed)
    {
      errno = ENOTCONN;
      return (nullptr);
    }
  if (!memchr(account.identity, 0, IDENTITY_SIZE) || !account.identity[0])
    {
      errno = EINVAL;
      return (nullptr);
    }
  auto			&peer = found->second;
  if (peer.identity)
    {
      errno = EALREADY;
      return (nullptr);
    }
  const auto		participant = take_id(next_participant);
  if (!participant)
    return (nullptr);
  try
    {
      auto		identity = std::make_unique<t_bunny_identity>(account);
      identity->info = address;
      identity->auth_side = BAS_SERVER;
      identity->auth_phase = BAP_IDLE;
      identity->auth_started_at = 0;
      identity->last_challenge = 0;
      identity->validated = BIS_AWAITING_CONFIRMATION;
      identity->last_exchange = 0;
      participants.emplace(participant, address);
      peer.identity = std::move(identity);
      peer.participant = participant;
      return (peer.identity.get());
    }
  catch (...)
    {
      errno = ENOMEM;
      return (nullptr);
    }
}

t_bunny_identity		*Network::GetIdentity(const Info &address)
{
  auto			found = peers.find(address);
  if (found == peers.end() || found->second.failed || found->second.doomed)
    {
      errno = ENOTCONN;
      return (nullptr);
    }
  auto			*identity = found->second.identity.get();
  if (!identity)
    errno = ENOENT;
  return (identity);
}

bool				Network::UnbindIdentity(const Info &address)
{
  auto			found = peers.find(address);
  if (found == peers.end() || !found->second.identity)
    {
      errno = ENOENT;
      return (false);
    }
  auto			&peer = found->second;
  ForgetGroupParticipant(peer.participant);
  peer.participant = 0;
  network::Wipe(peer.identity.get(), sizeof(t_bunny_identity));
  peer.identity.reset();
  return (true);
}

t_bunny_participant_id		Network::GetParticipant(const Info &address) const
{
  auto			found = peers.find(address);
  if (found == peers.end() || found->second.failed || found->second.doomed ||
      !found->second.identity || found->second.identity->validated != BIS_IDENTITY_CONFIRMED)
    {
      errno = EACCES;
      return (0);
    }
  return (found->second.participant);
}

t_bunny_group_id		Network::CreateGroup(bool echo_sender)
{
  if (groups.size() >= BUNNY_NETWORK_MAX_GROUPS)
    {
      errno = ENOBUFS;
      return (0);
    }
  const auto		id = take_id(next_group);
  if (!id)
    return (0);
  try
    {
      groups.emplace(id, network::Group{echo_sender, {}});
      return (id);
    }
  catch (...)
    {
      errno = ENOMEM;
      return (0);
    }
}

bool				Network::DestroyGroup(t_bunny_group_id group)
{
  if (!groups.erase(group))
    {
      errno = ENOENT;
      return (false);
    }
  return (true);
}

bool				Network::SetGroupMember(t_bunny_group_id	group,
							t_bunny_participant_id	participant,
							unsigned		rights)
{
  if (!participant || (rights & ~(BGR_SEND | BGR_RECEIVE)))
    {
      errno = EINVAL;
      return (false);
    }
  auto			found = groups.find(group);
  if (found == groups.end())
    {
      errno = ENOENT;
      return (false);
    }
  auto			&members = found->second.members;
  if (!rights)
    {
      members.erase(participant);
      return (true);
    }
  auto			peer = participants.find(participant);
  if (peer == participants.end() || GetParticipant(peer->second) != participant)
    {
      errno = EACCES;
      return (false);
    }
  if (!members.count(participant) && members.size() >= BUNNY_NETWORK_MAX_GROUP_MEMBERS)
    {
      errno = ENOBUFS;
      return (false);
    }
  try
    {
      members[participant] = rights;
      return (true);
    }
  catch (...)
    {
      errno = ENOMEM;
      return (false);
    }
}

uint64_t			Network::NextGroupRequest(void)
{
  return (take_id(next_group_request));
}

void				Network::GroupObserve(const t_bunny_group_result &result)
{
  if (group_response && !destroying)
    group_response(&result, group_response_data);
}

// Results themselves use tracked writes. If the origin's queue/socket fails,
// the server observer still learns that the report could not be delivered.
bool				Network::GroupReport(const t_bunny_group_result	&result,
						     bool			ciphered,
						     t_bunny_hash_algorithm	hash,
						     t_bunny_ciphering		cipher)
{
  auto			origin = participants.find(result.sender);
  if (origin == participants.end())
    {
      errno = ENOTCONN;
      return (false);
    }
  auto			*identity = GetIdentity(origin->second);
  if (!identity || identity->validated != BIS_IDENTITY_CONFIRMED)
    {
      errno = EACCES;
      return (false);
    }
  try
    {
      auto		bytes = packet(BSCT_GROUP_RESULT, result_size);
      char		*body = bytes.data() + prefix;
      put(body + 4, result.group, 8);
      put(body + 12, result.request, 8);
      put(body + 20, result.sender, 8);
      put(body + 28, result.message, 8);
      put(body + 36, result.recipient, 8);
      put(body + 44, result.status, 4);
      put(body + 48, result.errno_code, 4);
      put(body + 52, result.recipients, 4);
      put(body + 56, result.queued, 4);
      if (!seal(bytes, *identity, ciphered, hash, cipher))
	return (false);
      auto		peer = peers.find(origin->second);
      group_deliveries.push_back({this, result, peer->second.protocol.protocol == BP_UDP_RELIABLE,
	ciphered, true, hash, cipher});
      auto		saved = std::prev(group_deliveries.end());
      if (!SetMessage(origin->second, bytes.data(), bytes.size(), nullptr, nullptr, GroupProgress, &*saved))
	{
	  group_deliveries.erase(saved);
	  return (false);
	}
      return (true);
    }
  catch (...)
    {
      errno = ENOMEM;
      return (false);
    }
}

void				Network::GroupProgress(t_bunny_network_info,
						       t_bunny_write_status	status,
						       int			error,
						       void			*data)
{
  auto			*context = (network::GroupDelivery*)data;
  const auto		delivery = *context;
  auto			&owner = *delivery.owner;
  const bool		terminal = status == BWS_FAILED ||
    status == BWS_ACKNOWLEDGED || (status == BWS_SENT && !delivery.reliable);

  if (terminal)
    for (auto it = owner.group_deliveries.begin(); it != owner.group_deliveries.end(); ++it)
      if (&*it == context)
	{
	  owner.group_deliveries.erase(it);
	  break;
	}
  if (status != BWS_FAILED)
    {
      if (!delivery.report)
	{
	  auto			progress = delivery.result;

	  progress.status = status == BWS_QUEUED ? BGS_QUEUED :
	    status == BWS_SENT ? BGS_SENT : BGS_ACKNOWLEDGED;
	  owner.GroupObserve(progress);
	}
      return;
    }
  auto			result = delivery.result;
  result.status = delivery.report ? BGS_REPORT_FAILED : BGS_DELIVERY_FAILED;
  result.errno_code = error;
  bool			report_failed = false;
  int			report_error = 0;
  if (!delivery.report && !owner.GroupReport(result, delivery.ciphered, delivery.hash, delivery.cipher))
    {
      report_failed = true;
      report_error = errno;
    }
  // No container iteration or borrowed peer pointer survives the user callback.
  owner.GroupObserve(result);
  if (report_failed)
    {
      result.status = BGS_REPORT_FAILED;
      result.errno_code = report_error;
      owner.GroupObserve(result);
    }
}

t_bunny_standard_command_handling Network::RelayGroup
  (t_bunny_identity		*identity,
   t_bunny_standard_command	*command,
   size_t			size,
   bool				ciphered,
   t_bunny_hash_algorithm	hash,
   t_bunny_ciphering		cipher)
{
  if (!identity || identity->auth_side != BAS_SERVER || identity->validated != BIS_IDENTITY_CONFIRMED)
    return ((t_bunny_standard_command_handling)fail(EACCES));
  auto			peer = peers.find(info(identity->info));
  if (peer == peers.end() || peer->second.identity.get() != identity ||
      peer->second.failed || peer->second.doomed || !peer->second.participant)
    return ((t_bunny_standard_command_handling)fail(EACCES));
  if (!layout(command, size, BSCT_GROUP_SEND, request_size))
    return (BSCH_FAILURE);
  const char		*body = (const char*)command + prefix;
  const uint64_t	group = get(body + 4, 8),
			request = get(body + 12, 8);
  const size_t		length = get(body + 20, 4);
  if (!group || !request || length > BUNNY_NETWORK_GROUP_MAX_PAYLOAD || size != request_size + length)
    return ((t_bunny_standard_command_handling)fail(EINVAL));
  const auto		origin = peer->second.participant;
  t_bunny_group_result	accepted{group, origin, 0, request, 0, BGS_ACCEPTED, 0, 0, 0};
  auto			group_it = groups.find(group);
  const auto member = group_it == groups.end() ? std::map<t_bunny_participant_id, unsigned>::const_iterator{} :
  group_it->second.members.find(origin);
  if (group_it == groups.end() || member == group_it->second.members.end() || !(member->second & BGR_SEND))
    {
      accepted.status = BGS_REJECTED;
      accepted.errno_code = EACCES;
      const bool	reported = GroupReport(accepted, ciphered, hash, cipher);
      const int		report_error = errno;
      GroupObserve(accepted);
      if (!reported)
	{
	  accepted.status = BGS_REPORT_FAILED;
	  accepted.errno_code = report_error;
	  GroupObserve(accepted);
	}
      return ((t_bunny_standard_command_handling)fail(EACCES));
    }
  const auto		logical = take_id(next_group_message);
  if (!logical)
    return (BSCH_FAILURE);
  accepted.message = logical;
  std::vector<t_bunny_group_result>	failures;
  std::vector<t_bunny_group_result>	observations;
  std::vector<network::GroupDelivery*>	tracked;
  try
    {
      // No application callback is run while this membership snapshot is used.
      std::vector<t_bunny_participant_id>	destinations;
      for (const auto &member : group_it->second.members)
	if ((member.second & BGR_RECEIVE) && (member.first != origin || group_it->second.echo_sender))
	  destinations.push_back(member.first);
      accepted.recipients = (uint32_t)destinations.size();
      failures.reserve(destinations.size());
      observations.reserve(2 + 3 * destinations.size());
      tracked.reserve(destinations.size());
      auto		plain = packet(BSCT_GROUP_MESSAGE, message_size + length);
      char		*out = plain.data() + prefix;
      put(out + 4, group, 8);
      put(out + 12, request, 8);
      put(out + 20, origin, 8);
      put(out + 28, logical, 8);
      put(out + 36, length, 4);
      if (length)
	memcpy(plain.data() + message_size, body + 24, length);
      for (const auto destination : destinations)
	{
	  auto			outcome = accepted;
	  outcome.recipient = destination;
	  int			error = 0;
	  auto			address = participants.find(destination);
	  auto			*target = address == participants.end() ?
	    nullptr : GetIdentity(address->second);

	  if (!target || target->validated != BIS_IDENTITY_CONFIRMED)
	    error = ENOTCONN;
	  else
	    {
	      try
		{
		  auto			bytes = plain;
		  if (!seal(bytes, *target, ciphered, hash, cipher))
		    error = errno;
		  else
		    {
		      auto		target_peer = peers.find(address->second);
		      group_deliveries.push_back
			({
			  this, outcome,
			  target_peer->second.protocol.protocol == BP_UDP_RELIABLE,
			  ciphered, false, hash, cipher
			});
		      auto		saved = std::prev(group_deliveries.end());

		      if (SetMessage(address->second, bytes.data(), bytes.size(),
				     nullptr, nullptr, GroupProgress, &*saved))
			{
			  ++accepted.queued;
			  tracked.push_back(&*saved);
			}
		      else
			{
			  error = errno;
			  group_deliveries.erase(saved);
			}
		    }
		}
	      catch (...)
		{
		  error = ENOMEM;
		}
	    }
	  if (error)
	    {
	      outcome.status = BGS_DELIVERY_FAILED;
	      outcome.errno_code = error;
	      failures.push_back(outcome);
	    }
	}
    }
  catch (...)
    {
      return ((t_bunny_standard_command_handling)fail(ENOMEM));
    }
  for (auto *delivery : tracked)
    delivery->result.queued = accepted.queued;
  identity->last_exchange = bunny_get_time() / 1e9;
  // Queue all wire reports first. Only then allow user callbacks to mutate peers/groups.
  observations.push_back(accepted);
  auto			report = [&](t_bunny_group_result result)
    {
      if (!GroupReport(result, ciphered, hash, cipher))
	{
	  result.status = BGS_REPORT_FAILED;
	  result.errno_code = errno;
	  observations.push_back(result);
	}
    };
  report(accepted);
  for (auto result : failures)
    {
      result.recipients = accepted.recipients;
      result.queued = accepted.queued;
      observations.push_back(result);
      report(result);
    }
  for (const auto &result : observations)
    GroupObserve(result);
  return (BSCH_SUCCESS);
}

t_bunny_standard_command_handling network::HandleGroupCommand(t_bunny_identity		*identity,
							      t_bunny_standard_command	*command,
							      size_t			size,
							      bool			ciphered,
							      t_bunny_hash_algorithm	hash,
							      t_bunny_ciphering		cipher)
{
  if (identity->validated != BIS_IDENTITY_CONFIRMED)
    return ((t_bunny_standard_command_handling)fail(EACCES));
  if (command->command == BSCT_GROUP_SEND)
    return (gl_network.RelayGroup(identity, command, size, ciphered, hash, cipher));
  if (identity->auth_side != BAS_CLIENT)
    return ((t_bunny_standard_command_handling)fail(EACCES));
  bool			valid = false;
  if (command->command == BSCT_GROUP_MESSAGE)
    {
      t_bunny_group_message	view{};
      valid = bunny_network_group_read(command, size, &view);
    }
  else if (command->command == BSCT_GROUP_RESULT)
    {
      t_bunny_group_result	view{};
      valid = bunny_network_group_read_result(command, size, &view);
    }
  if (!valid)
    {
      errno = EPROTO;
      return (BSCH_FAILURE);
    }
  identity->last_exchange = bunny_get_time() / 1e9;
  return (BSCH_TO_BE_DONE);
}

extern "C"
t_bunny_identity		*bunny_network_bind_identity
  (t_bunny_network_info		peer,
   const t_bunny_identity	*account)
{
  if (!account)
    {
      errno = EINVAL;
      return (nullptr);
    }
  return (gl_network.BindIdentity(info(peer), *account));
}

extern "C"
t_bunny_identity		*bunny_network_get_identity(t_bunny_network_info peer)
{
  return (gl_network.GetIdentity(info(peer)));
}

extern "C"
bool				bunny_network_unbind_identity(t_bunny_network_info peer)
{
  return (gl_network.UnbindIdentity(info(peer)));
}

extern "C"
t_bunny_participant_id		bunny_network_get_participant(t_bunny_network_info peer)
{
  return (gl_network.GetParticipant(info(peer)));
}

extern "C"
t_bunny_group_id		bunny_network_group_create(bool echo_sender)
{
  return (gl_network.CreateGroup(echo_sender));
}

extern "C"
bool				bunny_network_group_destroy(t_bunny_group_id group)
{
  return (gl_network.DestroyGroup(group));
}

extern "C"
bool				bunny_network_group_set_member
  (t_bunny_group_id		group,
   t_bunny_participant_id	participant,
   unsigned			rights)
{
  return (gl_network.SetGroupMember(group, participant, rights));
}

extern "C"
void				bunny_network_set_group_response
  (t_bunny_group_response	response,
   void				*data)
{
  gl_network.SetGroupResponse(response, data);
}

extern "C"
uint64_t			bunny_network_group_write
  (t_bunny_identity		*identity,
   t_bunny_group_id		group,
   const void			*data,
   size_t			size,
   bool				ciphered,
   t_bunny_hash_algorithm	hash,
   t_bunny_ciphering		cipher)
{
  if (!identity || identity->auth_side != BAS_CLIENT || identity->validated != BIS_IDENTITY_CONFIRMED)
    {
      errno = EACCES;
      return (0);
    }
  if (!group || (!data && size))
    {
      errno = EINVAL;
      return (0);
    }
  if (size > BUNNY_NETWORK_GROUP_MAX_PAYLOAD)
    {
      errno = EMSGSIZE;
      return (0);
    }
  const auto		request = gl_network.NextGroupRequest();
  if (!request)
    return (0);
  try
    {
      auto		bytes = packet(BSCT_GROUP_SEND, request_size + size);
      char		*body = bytes.data() + prefix;
      put(body + 4, group, 8);
      put(body + 12, request, 8);
      put(body + 20, size, 4);
      if (size)
	memcpy(bytes.data() + request_size, data, size);
      if (!seal(bytes, *identity, ciphered, hash, cipher) ||
	  !bunny_network_write(identity->info, bytes.data(), bytes.size()))
	return (0);
      return (request);
    }
  catch (...)
    {
      errno = ENOMEM;
      return (0);
    }
}

extern "C"
bool				bunny_network_group_read
  (const t_bunny_standard_command *command,
   size_t			size,
   t_bunny_group_message	*message)
{
  if (!message)
    {
      errno = EINVAL;
      return (false);
    }
  if (!layout(command, size, BSCT_GROUP_MESSAGE, message_size))
    return (false);
  const char		*body = (const char*)command + prefix;
  t_bunny_group_message	view
    {
      get(body + 4, 8), get(body + 20, 8), get(body + 12, 8), get(body + 28, 8),
      (const char*)command + message_size, (size_t)get(body + 36, 4)
    };

  if (!view.group || !view.sender || !view.request || !view.message ||
      view.size > BUNNY_NETWORK_GROUP_MAX_PAYLOAD || size != message_size + view.size)
    {
      errno = EPROTO;
      return (false);
    }
  *message = view;
  return (true);
}

extern "C"
bool				bunny_network_group_read_result
  (const t_bunny_standard_command	*command,
   size_t				size,
   t_bunny_group_result			*result)
{
  if (!result)
    {
      errno = EINVAL;
      return (false);
    }
  if (!layout(command, size, BSCT_GROUP_RESULT, result_size) || size != result_size)
    {
      errno = EPROTO;
      return (false);
    }
  const char		*body = (const char*)command + prefix;
  const auto		status = get(body + 44, 4),
			error = get(body + 48, 4);

  if (status > BGS_DELIVERY_FAILED || error > INT_MAX)
    {
      errno = EPROTO;
      return (false);
    }
  t_bunny_group_result	view
    {
      get(body + 4, 8), get(body + 20, 8), get(body + 36, 8), get(body + 12, 8),
      get(body + 28, 8), (t_bunny_group_status)status, (int)error,
      (uint32_t)get(body + 52, 4), (uint32_t)get(body + 56, 4)
    };

  if (!view.group || !view.sender || !view.request || view.queued > view.recipients ||
      (status == BGS_ACCEPTED && (!view.message || error || view.recipient)) ||
      (status == BGS_REJECTED &&
       (view.message || !error || view.recipient || view.queued || view.recipients)) ||
      (status == BGS_DELIVERY_FAILED && (!view.message || !view.recipient || !error)))
    {
      errno = EPROTO;
      return (false);
    }
  *result = view;
  return (true);
}
