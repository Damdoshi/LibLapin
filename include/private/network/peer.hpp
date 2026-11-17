// Jason Brillante "Damdoshi"
// Hanged Bunny Studio 2014-2026
// EFRITS SAS 2022-2026
// Pentacle Technologie 2008-2026
//
// Bibliothèque Lapin

#ifndef                         __LAPIN_NETWORK_PEER_HPP__
# define                        __LAPIN_NETWORK_PEER_HPP__
# include                       <stdint.h>
# include                       <deque>
# include                       <list>
# include                       <map>
# include                       <set>
# include                       <bitset>
# include                       <vector>
# include                       <memory>
# include                       "protocol.hpp"
# include                       "reliable_udp.hpp"
# include                       "communication.hpp"

/*
** il faut pouvoir accumuler des trucs a envoyer au joueur, meme quand
** il n'est pas connecté, afin de pouvoir rattraper le retard lorsqu'il revient
** DE FAIT: il faut que Peer soit mis au courant lorsqu'un truc est vraiment
** envoyé par un descriptor - car si ce n'est pas le cas, il faut relancer la
** demande d'écriture concernée
*/

namespace                       network
{
  class                         Descriptor;
  class                         Peer
  {
  private:
    struct                      ReliableUdpPending
    {
      uint32_t                  sequence = 0;
      std::vector<char>         packet;
      double                    first_send = 0;
      double                    last_send = 0;
      unsigned                  attempts = 0;
      t_bunny_written           wt = NULL;
      void                      *wtdata = NULL;
      t_bunny_write_status_callback
				status = NULL;
      void			*statusdata = NULL;
      size_t			charge = 0;
      double			queued_at = 0;
      bool			queued = false;
      bool			sent_notified = false;
    };

    Info                        info;
    ::Network			*network = NULL;
    size_t			queued_bytes = 0;
    size_t			queued_messages = 0;
    double			send_credit = 0;
    double			credit_date = 0;
    double			rate_scale = 1.0;
    double			rudp_srtt = 0;
    double			rudp_rttvar = 0;
    double			rudp_rto = RUDP_RESEND_DELAY;
    bool			failed = false;
    std::unique_ptr<t_bunny_identity>
				identity;
    t_bunny_participant_id	participant = 0;
    // Which descriptor are currently used for this peer
    std::set<Descriptor*>       descriptors;
    std::list<network::WriteRequest> outqueue;
    bool                        doomed = false;
    double                      last_message = 0;

    uint32_t                    rudp_next_sequence = 0;
    uint32_t                    rudp_next_heartbeat_sequence = 0;
    uint32_t                    rudp_last_received_sequence = 0;
    bool                        rudp_has_received_sequence = false;
    std::map<uint32_t, ReliableUdpPending> rudp_pending;
    std::map<uint32_t, double>   rudp_pending_heartbeats;
    double                      rudp_last_heartbeat = 0;
    double                      rudp_last_heartbeat_response = 0;
    double                      rudp_usual_delay = 0;
    std::bitset<RUDP_DELIVERED_HISTORY> rudp_received;
#ifndef				NDEBUG
    std::set<uint32_t>          rudp_test_dropped_data_sequences;
    std::set<uint32_t>          rudp_test_dropped_ack_sequences;
#endif

    ProtoSpec                   protocol;

    // Transfert de demande d'écriture de Peer a Descriptor
    bool                        TransfertWriteRequest(void);
    bool			ReliableUdpTick(double			now);
    double			Timeout(void) const;
    bool			CanSend(size_t				bytes,
					double				now);
    void			Consume(size_t				bytes);
    void			ObserveRtt(double			sample);
    void			Finish(size_t				charge);
    void			Fail(int				error);

    friend class                ::Network;
    friend class                Descriptor;

  public:
    operator                    bool (void) const;
    operator                    const Info & (void) const;
    operator                    int (void) const;

    void                        SetProtocol(Protocol                    pcol,
                                            size_t                      size,
                                            char                        terminator,
                                            int                         timeout,
                                            bool                        resed);
    void                        SetProtocol(ProtoSpec const             &spec);

    // Associer ou retirer un descripteur du pair
    bool                        AttachDescriptor(Descriptor             &desc,
                                                 const ProtoSpec        &proto,
                                                 const Info             *info = NULL);
    Peer                        &operator<<(Descriptor                  &desc);
    bool                        DetachDescriptor(const Descriptor        &desc);
    Peer                        &operator>>(const Descriptor            &desc);

    // Dépot d'une demande d'écriture
    bool                        SetMessage(const char                   *data,
                                           size_t                       len,
                                           t_bunny_written              wt = NULL,
                                           void                         *wtdata = NULL,
                                           t_bunny_write_status_callback status = NULL,
					   void				*statusdata = NULL);
    template <typename          T>
    bool                        SetMessage(T const                      &data,
                                           t_bunny_written              wt = NULL,
                                           void                         *wtdata = NULL)
    {
      return (SetMessage((const char*)&data, sizeof(data), wt, wtdata));
    }
    template <typename          T>
    Peer                        &operator<<(T const                     &data)
    {
      if (SetMessage(data) == false)
        throw IOException("Operator<< failed in cascade of a Write failure");
      return (*this);
    }
    bool                        PopWriteRequest(void);

    // On établi un nouvel ensemble d'information
    Peer                        &operator=(const Info                   &info);
    // On identifie que le pair est celui qu'on cherche ou pas
    bool                        operator==(const Info                   &info);
    bool                        operator!=(const Info                   &info);

    bool                        Doom(void);
    bool                        Close(void);

    bool                        Dump(t_bunny_configuration              *cnf) const;

    Peer(void);
    ~Peer(void);
  };
}


#endif  //                      __LAPIN_NETWORK_PEER_HPP__
