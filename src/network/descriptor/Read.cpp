// Jason Brillante "Damdoshi"
// Hanged Bunny Studio 2014-2026
// EFRITS SAS 2022-2026
// Pentacle Technologie 2008-2026
//
// Bibliothèque Lapin

#include	<poll.h>
#include <algorithm>
#include	<arpa/inet.h>
#include	<errno.h>
#include	<stdlib.h>
#include	<string.h>
#include	"lapin.h"
#include	"private/network/network.hpp"
#include	"private/network/reliable_udp.hpp"

#ifndef		NDEBUG
static bool	should_drop_mod_once(const char			*envname,
				     uint32_t			sequence,
				     std::set<uint32_t>		&already)
{
  const char	*env = getenv(envname);
  int		mod;

  if (env == NULL || *env == 0)
    return (false);
  mod = atoi(env);
  if (mod <= 0)
    return (false);
  if ((sequence % (uint32_t)mod) != 0)
    return (false);
  if (already.find(sequence) != already.end())
    return (false);
  already.insert(sequence);
  return (true);
}

static bool	should_drop_seq_once(const char			*envname,
				     uint32_t			sequence,
				     std::set<uint32_t>		&already)
{
  const char	*env = getenv(envname);
  char		*end;
  unsigned long target;

  if (env == NULL || *env == 0)
    return (false);
  target = strtoul(env, &end, 10);
  if (end == env || *end != '\0')
    return (false);
  if (target != (unsigned long)sequence)
    return (false);
  if (already.find(sequence) != already.end())
    return (false);
  already.insert(sequence);
  return (true);
}
#endif

static bool	queue_rudp_control(std::list<network::Communication> &outqueue,
			       struct pollfd			*pollfd,
			       const network::Info		&rinfo,
			       network::ReliableUdpPacketType type,
			       uint32_t				sequence,
			       uint32_t				acknowledge)
{
  network::ReliableUdpHeader hdr;

  memset(&hdr, 0, sizeof(hdr));
  hdr.magic = htonl(network::RUDP_MAGIC);
  hdr.version = network::RUDP_VERSION;
  hdr.type = type;
  hdr.header_size = htons((uint16_t)sizeof(network::ReliableUdpHeader));
  hdr.sequence = htonl(sequence);
  hdr.acknowledge = htonl(acknowledge);
  try
    {
      outqueue.emplace_front(rinfo, (const char*)&hdr, sizeof(hdr), nullptr, nullptr);
      outqueue.front().control = true;
    }
  catch (...)
    {
      return (false);
    }
  pollfd->events |= POLLOUT;
  return (true);
}

static bool     queue_read_error(std::list<network::Communication> &inqueue,
                                 const network::Info              &info,
                                 int                              err)
{
  try
    {
      inqueue.emplace_back(BCT_RECVFROM_ERROR, err);
      inqueue.back().info = info;
    }
  catch (...)
    {
      return (false);
    }
  return (true);
}

bool		network::Descriptor::Read(void)
{
  ProtoSpec	specs{protocol};
  ssize_t	len;
  Info		rinfo;

  // Si le buffer n'est pas établi, on l'établi. Si ca ne marche pas, on re essayera la prochaine fois
  if (inbuffer_size == 0)
    {
      size_t read_size = specs.size;
      if (specs.protocol == BP_TCP_SIZED_PLUS_DATA)
        read_size = std::max(read_size, sizeof(uint32_t));

      // BP_UDP_RELIABLE expose specs.size comme taille utile maximale.
      // Sur le fil, le datagramme contient en plus l'en-tête RUDP interne.
      if (specs.protocol == BP_UDP_RELIABLE)
	read_size += sizeof(ReliableUdpHeader);
      if ((inbuffer = (char*)bunny_malloc(read_size)) == NULL)
	return (false);
      spdbuffer = (struct size_plus_data*)inbuffer;
      inbuffer_size = read_size; // Default len
    }

  // Si il reste de la place dans le buffer, on lit, sinon on indique qu'on a rien lu
  if (inbuffer_size - rcursor > 0)
    {
      if (istcp(specs.protocol))
	{
	  rinfo = info;
	  len = recv(fd, &inbuffer[rcursor], inbuffer_size - rcursor, 0);
	}
      else
	{
          rinfo.socklen = sizeof(rinfo.sockaddr);
          struct iovec vector = {inbuffer, inbuffer_size};
          struct msghdr message = {};
          message.msg_name = &rinfo.sockaddr;
          message.msg_namelen = rinfo.socklen;
          message.msg_iov = &vector;
          message.msg_iovlen = 1;
          len = recvmsg(fd, &message, 0);
          rinfo.socklen = message.msg_namelen;
          if (len >= 0 && (message.msg_flags & MSG_TRUNC))
            {
              queue_read_error(inqueue, rinfo, EMSGSIZE);
              return true;
            }
	}
      if (len == -1)
	{
	  if (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK)
	    return (true);
	  queue_read_error(inqueue, info, errno);
	  Doom();
	  return (false);
	}

      // On regarde si le pair dont on a recu un message est deja present
      auto it = network->peers.find(rinfo);
      if (it == network->peers.end())
	// On indique qu'il y a un nouveau pair
	inqueue.emplace_back(rinfo, true);

      // Création eventuelle du nouveau pair - ou récupération de l'existant
      auto &peer = network->peers[rinfo];

      // Récupération du protocole du pair
      specs = peer.protocol;
      if (!specs)
	specs = protocol;

      // La connexion est perdue
      if (len == 0 && istcp(specs.protocol))
	{
	  // Préviens la déconnexion d'un client
	  inqueue.emplace_back(rinfo, false);
	  return (Close(ECONNRESET));
	}

      // On ajoute le pair au descripteur si ce n'est pas deja fait
      if (peer.descriptors.find(this) == peer.descriptors.end())
	if (peer.AttachDescriptor(*this, specs, &rinfo) == false && peer.descriptors.size() == 0)
	  network->peers.erase(rinfo);

      if (specs.protocol != BP_UDP_RELIABLE)
        peer.last_message = bunny_get_time() / 1e9;
    }
  else
    len = 0;

  if (specs.protocol == BP_UDP_RELIABLE)
    {
      auto it = network->peers.find(rinfo);

      if (it == network->peers.end())
	return (false);
      if ((size_t)len < sizeof(ReliableUdpHeader))
	return (true);

      ReliableUdpHeader *hdr = (ReliableUdpHeader*)inbuffer;
      uint32_t	magic = ntohl(hdr->magic);
      uint16_t	header_size = ntohs(hdr->header_size);
      uint32_t	sequence = ntohl(hdr->sequence);
      uint32_t	acknowledge = ntohl(hdr->acknowledge);
      uint32_t	payload_size = ntohl(hdr->payload_size);
      Peer	&peer = it->second;

      if (magic != RUDP_MAGIC || hdr->version != RUDP_VERSION || header_size != sizeof(ReliableUdpHeader))
	return (true);
      if ((size_t)len != (size_t)header_size + payload_size || payload_size > specs.size)
        return true;
      if (hdr->type < RUDP_DATA || hdr->type > RUDP_HEARTBEAT_RESPONSE ||
          (hdr->type != RUDP_DATA && payload_size != 0)) return true;
      peer.last_message = bunny_get_time() / 1e9;

      double now = bunny_get_time() / 1e9;

      if (hdr->type == RUDP_ACK)
	{
#ifndef		NDEBUG
	  if (should_drop_mod_once("LIBLAPIN_RUDP_DROP_ACK_MOD", acknowledge, peer.rudp_test_dropped_ack_sequences)
	      || should_drop_seq_once("LIBLAPIN_RUDP_DROP_ACK_SEQ", acknowledge, peer.rudp_test_dropped_ack_sequences))
	    return (true);
#endif
	  auto pit = peer.rudp_pending.find(acknowledge);
	  if (pit != peer.rudp_pending.end())
	    {
              // Ignore ACKs for data that has not actually left the socket.
              if (pit->second.attempts == 0) return true;
              if (pit->second.attempts == 1) peer.ObserveRtt(now - pit->second.first_send);
              network->Notify(rinfo, BWS_ACKNOWLEDGED, 0, pit->second.status, pit->second.statusdata);
              network->NotifyWritten(rinfo, pit->second.wt, pit->second.wtdata);
              peer.Finish(pit->second.charge);
              // A retransmission may be queued when an earlier ACK arrives.
              for (auto *desc : peer.descriptors)
                for (auto queued = desc->outqueue.begin(); queued != desc->outqueue.end();)
                  if (queued->reliable_data && queued->info == rinfo && queued->sequence == acknowledge)
                    queued = desc->outqueue.erase(queued);
                  else ++queued;
              peer.rudp_pending.erase(pit);
	    }
	  return (true);
	}

      if (hdr->type == RUDP_HEARTBEAT)
	{
	  if (queue_rudp_control(outqueue, pollfd, rinfo, RUDP_HEARTBEAT_RESPONSE, 0, sequence) == false)
	    return (false);
	  return (true);
	}

      if (hdr->type == RUDP_HEARTBEAT_RESPONSE)
	{
	  auto hit = peer.rudp_pending_heartbeats.find(acknowledge);

	  if (hit != peer.rudp_pending_heartbeats.end())
	    {
              peer.ObserveRtt(now - hit->second);
	      peer.rudp_last_heartbeat_response = now;
	      peer.rudp_pending_heartbeats.erase(hit);
	    }
	  return (true);
	}

      if (hdr->type != RUDP_DATA)
	return (true);

#ifndef		NDEBUG
      // Test hook volontairement privé: simule une perte avant ACK et avant livraison.
      // La retransmission doit donc réparer le trou.
      if (should_drop_mod_once("LIBLAPIN_RUDP_DROP_DATA_MOD", sequence, peer.rudp_test_dropped_data_sequences)
	  || should_drop_seq_once("LIBLAPIN_RUDP_DROP_DATA_SEQ", sequence, peer.rudp_test_dropped_data_sequences))
	return (true);
#endif

      // Serial-number window, including wraparound. Old values are never
      // reclassified as new merely because their delivery record was evicted.
      bool newer = !peer.rudp_has_received_sequence ||
        (sequence != peer.rudp_last_received_sequence &&
         (uint32_t)(sequence - peer.rudp_last_received_sequence) < 0x80000000u);
      uint32_t age = newer ? 0 : peer.rudp_last_received_sequence - sequence;
      if (!newer && age >= RUDP_DELIVERED_HISTORY) return true;
      if (!newer && peer.rudp_received[age])
        return queue_rudp_control(outqueue, pollfd, rinfo, RUDP_ACK, 0, sequence);
      try { inqueue.emplace_back(rinfo, (size_t)payload_size); }
      catch (...) { queue_read_error(inqueue, rinfo, ENOMEM); return true; }
      if (payload_size) memcpy(inqueue.back().data, &inbuffer[header_size], payload_size);
      if (newer)
        {
          if (peer.rudp_has_received_sequence)
            peer.rudp_received <<= (uint32_t)(sequence - peer.rudp_last_received_sequence);
          else peer.rudp_received.reset();
          peer.rudp_last_received_sequence = sequence;
          peer.rudp_has_received_sequence = true;
        }
      peer.rudp_received.set(age);
      // ACK only after the complete message has been accepted locally.
      queue_rudp_control(outqueue, pollfd, rinfo, RUDP_ACK, 0, sequence);
      rcursor = 0;
      return (true);
    }

  // UDP ou TCP IMMEDIATE
  if (isimmediate(specs.protocol))
    {
      // Aucun traitement n'est à faire ici: on a ce qu'on veut
      // On fait l'ajout, même si len est vide, car on
      // peut recevoir un datagramme de longueur 0.
      return (ShiftInBuffer(rinfo, specs, (size_t)len));
    }

  /// TCP
  if (specs.protocol == BP_TCP_FIXED_SIZE)
    {
      // Normalement, on ne peut pas dépasser inbufer.size()
      // Car la lecture dans le buffer est conditionné à cette taille
      if ((size_t)len + rcursor == inbuffer_size)
	return (ShiftInBuffer(rinfo, specs));
      rcursor += len;
    }

  /// TCP
  if (specs.protocol == BP_TCP_SIZED_PLUS_DATA)
    {
      size_t total;

      rcursor += len;
      while (rcursor >= sizeof(spdbuffer->size))
	{
	  size_t payload_size = (size_t)ntohl(spdbuffer->size);

	  // Infraction au protocole
	  if (payload_size > specs.size)
	    {
	      Close();
	      return (false);
	    }
	  total = payload_size + sizeof(spdbuffer->size);
	  // Si le buffer ne permet pas d'enregistrer le paquet entier, on augmente sa taille
	  if (total > inbuffer_size)
	    {
	      char *tmp;

	      if ((tmp = (char*)bunny_realloc(inbuffer, total)) == NULL)
		return (false);
	      while (inbuffer_size < total)
		tmp[inbuffer_size++] = 0;
	      inbuffer = tmp;
	      spdbuffer = (struct size_plus_data*)inbuffer;
	    }
	  if (rcursor < total)
	    return (true);
	  // Au cas où l'on ai recu plusieurs paquets d'un coup
	  // ce que la LibLapin ne fait *pas* - donc en face,
	  if (ExtractFromInBuffer(rinfo, specs, total) == false)
	    return (false);
	}
      return (true);
    }

  /// TCP
  if (specs.protocol == BP_TCP_TERMINATED_DATA)
    {
      char	*term;

      rcursor += len; /// On gèrera tous les paquets qu'on a recu.
      while ((term = (char*)memchr(inbuffer, specs.terminator, rcursor)) != NULL)
	if (ExtractFromInBuffer(rinfo, specs, term - inbuffer) == false)
	  return (false);
      // Infraction au protocole
      if (rcursor >= specs.size && specs.size != 0)
	{
	  Close();
	  return (false);
	}
      return (true);
    }
  return (true);
}
