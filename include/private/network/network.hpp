// Jason Brillante "Damdoshi"
// Hanged Bunny Studio 2014-2024
// EFRITS SAS 2022-2024
// Pentacle Technologie 2008-2024
//
// Bibliothèque Lapin

#ifndef			__LAPIN_NETWORK_HPP__
# define		__LAPIN_NETWORK_HPP__
# include		<sys/select.h>
# include		<sys/types.h>
# include		<poll.h>
# include		<array>
# include		<map>
# include		"descriptor.hpp"
# include		"peer.hpp"
# include		"group.hpp"

class			Network
{
public:
  using Descriptor	= network::Descriptor;
  using Info		= network::Info;
  using Protocol	= network::Protocol;
  using Communication	= network::Communication;
  using Peer		= network::Peer;

protected:
  // Contacts identifiés
  std::map<Info, Peer>	peers;
  // Connexions réseaux diverses
  std::array<Descriptor, FD_SETSIZE> descriptors;
  struct pollfd		pollfd[FD_SETSIZE];
  // Plus grand index dans pollfd/descriptors a avoir été utilisé
  size_t		nbr;
  size_t			outgoing_bytes = 0;
  size_t			outgoing_messages = 0;
  bool				destroying = false;
  std::list<network::WriteNotification>
				notifications;
  std::map<t_bunny_group_id, network::Group>
				groups;
  std::map<t_bunny_participant_id, Info>
				participants;
  std::list<network::GroupDelivery>
				group_deliveries;
  uint64_t			next_participant = 1,
				next_group = 1,
				next_group_request = 1,
				next_group_message = 1;
  t_bunny_group_response	group_response = nullptr;
  void				*group_response_data = nullptr;

  bool				GroupReport(const t_bunny_group_result &,
					    bool,
					    t_bunny_hash_algorithm,
					    t_bunny_ciphering);
  void				GroupObserve(const t_bunny_group_result &);
  static void			GroupProgress(t_bunny_network_info,
					      t_bunny_write_status,
					      int,
					      void *);

  void				Notify
    (const Info				&info,
     t_bunny_write_status		status,
     int				error,
     t_bunny_write_status_callback	callback,
     void				*user_data);
  void				NotifyWritten(const Info	&info,
					      t_bunny_written	callback,
					      void		*user_data);
  void				DispatchNotifications(void);

  void			MoveWriteRequest(void);

  friend		network::Descriptor;
  friend		network::Peer;

public:
  // On veut ouvrir un serveur ou un client.
  Info			Open(network::ProtoSpec const	&protocol,
			     uint16_t			port = 0x6279, // "by"
			     const std::string		&ip = "");

  // Résoudre les opérations d'écriture et de lecture
  double		operator()(double		timeout = 0.02,
				   bool			return_asap = false);
  double		Poll(double			timeout = 0.02,
			     bool			return_asap = false);

  // Information sur les paquets en attente de récupération
  // et les paquets en attente d'envoi
  int			GetReceivedPacketCount(void) const;
  int			GetSendingPacketCount(void) const;
  // Est ce que je suis vide en lecture?
  operator		bool (void) const;

  // Ecrire un message a quelqu'un
  bool			SetMessage(Info			info,
				   const char		*data,
				   size_t		len,
				   t_bunny_written	wt = NULL,
				   void			*wtdata = NULL,
				   t_bunny_write_status_callback status = NULL,
				   void			*statusdata = NULL);
  template <typename T>
  bool			SetMessage(Info			info,
				   T const		&r,
				   t_bunny_written	wt = NULL,
				   void			*wtdata = NULL)
  {
    return (SetMessage(info, (const char*)&r, sizeof(r), wt, wtdata));
  }

  bool				SetLimits(const Info			&info,
					  const t_bunny_network_limits	&limits);

  t_bunny_identity		*BindIdentity(const Info		&,
					      const t_bunny_identity	&);
  t_bunny_identity		*GetIdentity(const Info &);
  bool				UnbindIdentity(const Info &);
  t_bunny_participant_id	GetParticipant(const Info &) const;
  t_bunny_group_id		CreateGroup(bool);
  bool				DestroyGroup(t_bunny_group_id);
  bool				SetGroupMember(t_bunny_group_id,
					       t_bunny_participant_id,
					       unsigned);
  void				SetGroupResponse(t_bunny_group_response	callback,
						 void			*data)
  {
    group_response = callback;
    group_response_data = data;
  }

  uint64_t			NextGroupRequest(void);
  t_bunny_standard_command_handling RelayGroup
    (t_bunny_identity		*,
     t_bunny_standard_command	*,
     size_t,
     bool,
     t_bunny_hash_algorithm,
     t_bunny_ciphering);

  // Also used by the transport on failure/closure, before an address is reused.
  void				ForgetGroupParticipant(t_bunny_participant_id	participant)
  {
    participants.erase(participant);
    if (participant)
      for (auto &entry : groups)
	entry.second.members.erase(participant);
  }

  // Récupérer un message en attente
  bool			GetMessage(Communication	&com);

  // Commencer à clore la conversation avec un pair ou avec un service réseau
  bool			Doom(const Info			&info);
  bool			Doom(int			fd);
  // Arreter de parler a un pair ou fermer un service réseau tout de suite
  bool			Close(const Info		&info);

  int			Dump(int			fd) const;

  Network(void);
  ~Network(void);
};

extern Network		gl_network;

#endif	//		__LAPIN_NETWORK_HPP__
