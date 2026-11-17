/*
** Jason Brillante "Damdoshi"
** Hanged Bunny Studio 2014-2025
**
** Bibliotheque Lapin
*/

/*!
** \file network.h
** The network module contains facilities to create an asynchronous TCP
** server and a TCP client.
*/

#ifndef				__LAPIN_NETWORK_H__
# define			__LAPIN_NETWORK_H__
# if				!defined(__LAPIN_H__)
#  error			You cannot include this file directly.
# endif
# include			<sys/types.h>
# include			<sys/socket.h>
# include			<netinet/in.h>


/**
 * @doc
 * @doc-symbol network
 * @doc-kind module
 * @doc-module network
 * @doc-order 0
 * @doc-since 0
 * @doc-until latest
 * @doc-level advanced
 *
 * @doc-lang en
 * @brief Provides asynchronous peer-oriented network transports.
 * @description The current public API opens endpoints described by t_bunny_network_info, supports several TCP/UDP framing modes and exchanges t_bunny_communication messages through the LibLapin event/network internals.
 * @header lapin/network.h
 *
 * @doc-lang fr
 * @brief Fournit des transports réseau asynchrones orientés pairs.
 * @description L'API publique actuelle ouvre des extrémités décrites par t_bunny_network_info, prend en charge plusieurs modes de tramage TCP/UDP et échange des t_bunny_communication via les internes événement/réseau de la LibLapin.
 * @header lapin/network.h
 */

/**
 * @doc
 * @doc-symbol BUNNY_NETWORK_MAXIMUM_PACKET_SIZE
 * @doc-kind macro
 * @doc-module network
 * @doc-order 10
 * @doc-since 12
 * @doc-until latest
 * @doc-level advanced
 *
 * @doc-lang en
 * @brief Maximum payload size accepted by the network layer.
 * @description Its value is 128 KiB.
 *
 * @doc-lang fr
 * @brief Taille maximale de charge utile acceptée par la couche réseau.
 * @description Sa valeur est 128 Kio.
 */
# define			BUNNY_NETWORK_MAXIMUM_PACKET_SIZE		(128 * 1024)


/**
 * @doc
 * @doc-symbol t_bunny_network
 * @doc-kind type
 * @doc-module network
 * @doc-order 20
 * @doc-since 0
 * @doc-until latest
 * @doc-level advanced
 *
 * @doc-lang en
 * @brief Abstract legacy network object type.
 * @description This typedef is kept as an opaque handle type for compatibility with code that refers to abstract network objects. The current API primarily manipulates t_bunny_network_info.
 * @see t_bunny_network_info
 *
 * @doc-lang fr
 * @brief Type abstrait historique d'objet réseau.
 * @description Ce typedef est conservé comme type de handle opaque pour compatibilité avec le code qui mentionne des objets réseau abstraits. L'API actuelle manipule surtout t_bunny_network_info.
 * @see t_bunny_network_info
 */
typedef void			t_bunny_network;


/**
 * @doc
 * @doc-symbol t_bunny_network_info
 * @doc-kind struct
 * @doc-module network
 * @doc-order 30
 * @doc-since 12
 * @doc-until latest
 * @doc-level advanced
 *
 * @doc-lang en
 * @brief Identifies a local or remote network endpoint.
 * @field sockaddr IPv4 socket address.
 * @field socklen Size of sockaddr.
 * @description Values of this type are used as handles by the current network API. They can describe an opened local transport or a remote peer.
 * @see bunny_new_network_info, bunny_network_open, bunny_network_write
 *
 * @doc-lang fr
 * @brief Identifie une extrémité réseau locale ou distante.
 * @field sockaddr Adresse de socket IPv4.
 * @field socklen Taille de sockaddr.
 * @description Les valeurs de ce type servent de handles à l'API réseau actuelle. Elles peuvent décrire un transport local ouvert ou un pair distant.
 * @see bunny_new_network_info, bunny_network_open, bunny_network_write
 */
typedef struct			s_bunny_network_info
{
  struct sockaddr_in		sockaddr;
  socklen_t			socklen;
}				t_bunny_network_info;

int				bunny_infocmp(t_bunny_network_info		a,
					      t_bunny_network_info		b);
t_bunny_network_info		bunny_new_network_info(const char		*ip,
						       uint16_t			port);


/**
 * @doc
 * @doc-symbol t_bunny_comtype
 * @doc-kind enum
 * @doc-module network
 * @doc-order 100
 * @doc-since 0
 * @doc-until latest
 * @doc-level advanced
 *
 * @doc-lang en
 * @brief Describes the kind of network communication received.
 * @value BCT_NOTHING No event.
 * @value BCT_NETCONNECTED A peer has connected.
 * @value BCT_NETDISCONNECTED A peer has disconnected.
 * @value BCT_MESSAGE A message payload is available.
 * @value BCT_POLL_ERROR Polling failed.
 * @value BCT_SENDTO_ERROR Sending failed.
 * @value BCT_RECVFROM_ERROR Receiving failed.
 * @value BCT_MALLOC_ERROR Allocation failed while handling network data.
 * @see t_bunny_communication
 *
 * @doc-lang fr
 * @brief Décrit le type de communication réseau reçue.
 * @value BCT_NOTHING Aucun événement.
 * @value BCT_NETCONNECTED Un pair s'est connecté.
 * @value BCT_NETDISCONNECTED Un pair s'est déconnecté.
 * @value BCT_MESSAGE Une charge utile de message est disponible.
 * @value BCT_POLL_ERROR Le polling a échoué.
 * @value BCT_SENDTO_ERROR L'envoi a échoué.
 * @value BCT_RECVFROM_ERROR La réception a échoué.
 * @value BCT_MALLOC_ERROR Une allocation a échoué pendant le traitement réseau.
 * @see t_bunny_communication
 */
typedef enum			e_bunny_comtype
  {
    BCT_NOTHING			= 0,
    BCT_NETCONNECTED		= 1,
    BCT_NETDISCONNECTED		= 2,
    BCT_MESSAGE			= 3,
    BCT_POLL_ERROR		= 4,
    BCT_SENDTO_ERROR		= 5,
    BCT_RECVFROM_ERROR		= 6,
    BCT_MALLOC_ERROR		= 7
  }				t_bunny_comtype;


/**
 * @doc
 * @doc-symbol t_bunny_communication
 * @doc-kind struct
 * @doc-module network
 * @doc-order 240
 * @doc-since 0
 * @doc-until latest
 * @doc-level advanced
 *
 * @doc-lang en
 * @brief Represents one network event or message.
 * @field comtype Event kind.
 * @field info Peer or endpoint involved in the event.
 * @field time Event time.
 * @field data Message data. For BCT_MESSAGE, ownership is transferred to the user and it must be released with bunny_free.
 * @field size Message size in bytes.
 * @field errno_code System error code when comtype reports an error.
 * @see t_bunny_comtype, bunny_network_write
 *
 * @doc-lang fr
 * @brief Représente un événement ou message réseau.
 * @field comtype Type d'événement.
 * @field info Pair ou extrémité impliqué dans l'événement.
 * @field time Date de l'événement.
 * @field data Données du message. Pour BCT_MESSAGE, la possession est transférée à l'utilisateur et la mémoire doit être libérée avec bunny_free.
 * @field size Taille du message en octets.
 * @field errno_code Code d'erreur système lorsque comtype signale une erreur.
 * @see t_bunny_comtype, bunny_network_write
 */
typedef struct			s_bunny_communication
{
  t_bunny_comtype		comtype;
  t_bunny_network_info		info;
  double			time;
  char				*data;	// This data is now owned by user. free with bunny_free.
  size_t			size;
  int				errno_code;
}				t_bunny_communication;

/* Headless/manual event loop. poll waits at most timeout milliseconds; inbox
** counts pending events. read transfers ownership of data (free with bunny_free)
** and returns BCT_NOTHING when empty. Use on the same thread as the other APIs.
*/
double				bunny_network_poll(double		timeout);
t_bunny_communication		bunny_network_read(void);
int				bunny_network_inbox(void);
int				bunny_network_outbox(void);


/**
 * @doc
 * @doc-symbol t_bunny_protocol
 * @doc-kind enum
 * @doc-module network
 * @doc-order 280
 * @doc-since 0
 * @doc-until latest
 * @doc-level advanced
 *
 * @doc-lang en
 * @brief Selects the transport and packet framing mode.
 * @value BP_UDP_IMMEDIATE UDP transport delivering received datagrams immediately.
 * @value BP_TCP_IMMEDIATE TCP transport delivering received bytes immediately.
 * @value BP_UDP_RELIABLE Reliable UDP mode with message tracking, internal heartbeat, resend logic and ping estimation.
 * @value BP_TCP_FIXED_SIZE TCP mode where all packets have the same fixed size.
 * @value BP_TCP_SIZED_PLUS_DATA TCP mode where each packet is prefixed by a uint32_t size.
 * @value BP_TCP_TERMINATED_DATA TCP mode where packets are terminated by a byte marker.
 * @see bunny_network_open
 *
 * @doc-lang fr
 * @brief Sélectionne le transport et le mode de tramage des paquets.
 * @value BP_UDP_IMMEDIATE Transport UDP livrant immédiatement les datagrammes reçus.
 * @value BP_TCP_IMMEDIATE Transport TCP livrant immédiatement les octets reçus.
 * @value BP_UDP_RELIABLE Mode UDP fiable avec suivi de messages, heartbeat interne, renvoi automatique et estimation de ping.
 * @value BP_TCP_FIXED_SIZE Mode TCP où tous les paquets ont une taille fixe.
 * @value BP_TCP_SIZED_PLUS_DATA Mode TCP où chaque paquet est préfixé par une taille uint32_t.
 * @value BP_TCP_TERMINATED_DATA Mode TCP où les paquets sont terminés par un marqueur d'un octet.
 * @see bunny_network_open
 */
typedef enum			e_bunny_protocol
  {
    BP_UDP_IMMEDIATE,		// UDP - Return immediatly read data
    BP_TCP_IMMEDIATE,		// TCP - Return immediatly read data
    BP_UDP_RELIABLE,		// UDP - In/out messages, internal heartbeat, reception confirmation, automatic resend and ping estimation
    BP_TCP_FIXED_SIZE,		// TCP - All packets have the same size
    BP_TCP_SIZED_PLUS_DATA,	// TCP - uint32_t + data
    BP_TCP_TERMINATED_DATA	// TCP - data + uint8_t
  }				t_bunny_protocol;

// Functions that are supposed to be used by programmers
t_bunny_network_info		bunny_network_open(t_bunny_protocol	pcol,
						   size_t		size,
						   char			terminator,
						   int			timeout, // mseconds
						   bool			resend,
						   uint16_t		port,
						   const char		*ip);
bool				bunny_network_doom(t_bunny_network_info	a);
bool				bunny_network_close(t_bunny_network_info	a);

int				bunny_network_dump(int			fd);


/**
 * @doc
 * @doc-symbol t_bunny_written
 * @doc-kind type
 * @doc-module network
 * @doc-order 370
 * @doc-since 12
 * @doc-until latest
 * @doc-level advanced
 *
 * @doc-lang en
 * @brief Callback called after a queued network write is completed.
 * @param a Endpoint or peer associated with the write.
 * @param wtdata User data passed to bunny_network_writec.
 * @see bunny_network_writec, bunny_network_write
 *
 * @doc-lang fr
 * @brief Callback appelé après la fin d'une écriture réseau en file.
 * @param a Extrémité ou pair associé à l'écriture.
 * @param wtdata Donnée utilisateur passée à bunny_network_writec.
 * @see bunny_network_writec, bunny_network_write
 */
typedef void			(*t_bunny_written)(t_bunny_network_info	a,
						   void			*wtdata);

/* Optional per-request progress notifications, dispatched by network_poll.
** QUEUED means ownership of a copy, SENT means accepted by the kernel,
** ACKNOWLEDGED is RUDP transport reception, FAILED is terminal.
** The legacy written callback keeps its meaning: ACK in RUDP, SENT otherwise.
*/
typedef enum			e_bunny_write_status
  {
    BWS_QUEUED,
    BWS_SENT,
    BWS_ACKNOWLEDGED,
    BWS_FAILED
  }				t_bunny_write_status;
typedef void			(*t_bunny_write_status_callback)
  (t_bunny_network_info,
   t_bunny_write_status,
   int				errno_code,
   void				*user_data);

typedef struct			s_bunny_network_limits
{
  size_t			queue_messages;
  size_t			queue_bytes;
  size_t			bytes_per_second;
  size_t			burst_bytes;
}				t_bunny_network_limits;

/* All fields must be positive. Applies to this endpoint and its current peers.
** Defaults per peer: 1024 requests, 4 MiB, 256 KiB/s, 4096-byte burst.
** There is also a global ceiling of 8192 requests / 16 MiB.
*/
bool				bunny_network_set_limits
  (t_bunny_network_info,
   const t_bunny_network_limits	*limits);
bool				bunny_network_write_status
  (t_bunny_network_info,
   const void			*,
   size_t,
   t_bunny_write_status_callback,
   void				*user_data);

bool				bunny_network_writec(t_bunny_network_info a,
						     const void		*data,
						     size_t		len,
						     t_bunny_written	wt,
						     void		*wtdata);

/**
 * @doc
 * @doc-symbol bunny_network_write
 * @doc-kind macro
 * @doc-module network
 * @doc-order 380
 * @doc-since 12
 * @doc-until latest
 * @doc-level advanced
 *
 * @doc-lang en
 * @brief Queues network data for sending without completion callback.
 * @param a Target endpoint or peer.
 * @param d Data to send.
 * @param l Data size in bytes.
 * @return-success Returns true if the write request was accepted.
 * @return-failure Returns false on error.
 * @see bunny_network_writec
 *
 * @doc-lang fr
 * @brief Met des données réseau en file d'envoi sans callback de fin.
 * @param a Extrémité ou pair cible.
 * @param d Données à envoyer.
 * @param l Taille des données en octets.
 * @return-success Renvoie true si la demande d'écriture est acceptée.
 * @return-failure Renvoie false en cas d'erreur.
 * @see bunny_network_writec
 */
# define			bunny_network_write(a, d, l)	\
  bunny_network_writec(a, d, l, NULL, NULL)


/**
 * @doc
 * @doc-symbol t_bunny_identity_status
 * @doc-kind enum
 * @doc-module network
 * @doc-order 500
 * @doc-since 12
 * @doc-until latest
 * @doc-level expert
 *
 * @doc-lang en
 * @brief Authentication state of a known network identity.
 * @value BIS_IDENTITY_REFUSED The identity challenge failed.
 * @value BIS_AWAITING_CONFIRMATION The identity exists but is not validated yet.
 * @value BIS_IDENTITY_CONFIRMED The identity has been validated.
 * @see t_bunny_identity
 *
 * @doc-lang fr
 * @brief État d'authentification d'une identité réseau connue.
 * @value BIS_IDENTITY_REFUSED Le défi d'identité a échoué.
 * @value BIS_AWAITING_CONFIRMATION L'identité existe mais n'est pas encore validée.
 * @value BIS_IDENTITY_CONFIRMED L'identité a été validée.
 * @see t_bunny_identity
 */
typedef enum			e_bunny_identity_status
  {
    BIS_IDENTITY_REFUSED	= -1,
    BIS_AWAITING_CONFIRMATION	=  0,
    BIS_IDENTITY_CONFIRMED	= +1
  }				t_bunny_identity_status;

// An array of t_bunny_identity is terminated by an empty char identity

/**
 * @doc
 * @doc-symbol IDENTITY_SIZE
 * @doc-kind macro
 * @doc-module network
 * @doc-order 510
 * @doc-since 12
 * @doc-until latest
 * @doc-level expert
 *
 * @doc-lang en
 * @brief Maximum storage size of an identity name, including its final zero byte.
 * @see t_bunny_identity, IDENTITY_SECRET_SIZE
 *
 * @doc-lang fr
 * @brief Taille maximale de stockage d'un nom d'identité, octet zéro final inclus.
 * @see t_bunny_identity, IDENTITY_SECRET_SIZE
 */
# define			IDENTITY_SIZE				64

/**
 * @doc
 * @doc-symbol IDENTITY_SECRET_SIZE
 * @doc-kind macro
 * @doc-module network
 * @doc-order 515
 * @doc-since 12
 * @doc-until latest
 * @doc-level expert
 *
 * @doc-lang en
 * @brief Storage size of an identity secret in bytes.
 * @see t_bunny_identity, IDENTITY_SIZE
 *
 * @doc-lang fr
 * @brief Taille de stockage d'un secret d'identité en octets.
 * @see t_bunny_identity, IDENTITY_SIZE
 */
# define			IDENTITY_SECRET_SIZE			64

/* Local side running bunny_handle_standard_command. A zero-initialized
** identity is a server-side account; a client must set auth_side explicitly.
** This is independent from player/group permissions.
*/
typedef enum			e_bunny_authentication_side
  {
    BAS_SERVER			= 0,
    BAS_CLIENT			= 1
  }				t_bunny_authentication_side;

typedef enum			e_bunny_authentication_phase
  {
    BAP_IDLE			= 0,
    BAP_WAIT_RESPONSE,
    BAP_WAIT_RESULT
  }				t_bunny_authentication_phase;

/**
 * @doc
 * @doc-symbol t_bunny_identity
 * @doc-kind struct
 * @doc-module network
 * @doc-order 520
 * @doc-since 12
 * @doc-until latest
 * @doc-level expert
 *
 * @doc-lang en
 * @brief Stores identity and timing information for a known peer.
 * @field identity Zero-terminated identity name.
 * @field secret Shared secret associated with the identity.
 * @field validated Current identity validation state.
 * @field last_challenge Last challenge hash.
 * @field info Network endpoint associated with the identity.
 * @field usual_delay Estimated one-way communication delay.
 * @field estimated_clock_difference Estimated difference between local and remote clocks.
 * @field last_exchange Date of the last accepted exchange.
 * @field auth_side Local handler side; defaults to BAS_SERVER. Clients must set BAS_CLIENT.
 * @field auth_phase Pending challenge phase, managed by the handler.
 * @field auth_started_at Monotonic start time of the pending challenge phase.
 * @field auth_timeout Pending challenge deadline in seconds; zero selects ten seconds.
 * @see gl_bunny_identity, bunny_resolve_identity
 *
 * @doc-lang fr
 * @brief Stocke l'identité et les informations temporelles d'un pair connu.
 * @field identity Nom d'identité terminé par zéro.
 * @field secret Secret partagé associé à l'identité.
 * @field validated État courant de validation de l'identité.
 * @field last_challenge Dernier hachage de défi.
 * @field info Extrémité réseau associée à l'identité.
 * @field usual_delay Délai de communication aller estimé.
 * @field estimated_clock_difference Différence estimée entre horloges locale et distante.
 * @field last_exchange Date du dernier échange accepté.
 * @field auth_side Côté local du gestionnaire ; BAS_SERVER par défaut. Un client doit choisir BAS_CLIENT.
 * @field auth_phase Phase de défi en attente, gérée par le gestionnaire.
 * @field auth_started_at Date monotone de début de la phase de défi.
 * @field auth_timeout Délai du défi en secondes ; zéro sélectionne dix secondes.
 * @see gl_bunny_identity, bunny_resolve_identity
 */
typedef struct			s_bunny_identity
{
  char				identity[IDENTITY_SIZE]; // nul terminated
  char				secret[IDENTITY_SECRET_SIZE]; // 512 bits
  t_bunny_identity_status	validated;
  t_bunny_hash			last_challenge;
  t_bunny_network_info		info;
  double			usual_delay; // Last Back and forth / 2 delay
  double			estimated_clock_difference;
  double			last_exchange; // Last exchange date
  t_bunny_authentication_side	auth_side;
  t_bunny_authentication_phase	auth_phase; // Managed by the command handler.
  double			auth_started_at;
  double			auth_timeout; // Seconds; zero uses a 10-second pending-proof deadline.
}				t_bunny_identity;

// Currently connected users

/**
 * @doc
 * @doc-symbol gl_bunny_identity
 * @doc-kind variable
 * @doc-module network
 * @doc-order 530
 * @doc-since 12
 * @doc-until latest
 * @doc-level expert
 *
 * @doc-lang en
 * @brief Global array of currently known network identities.
 * @description The array is terminated by an entry whose identity string is empty.
 * @see t_bunny_identity, bunny_resolve_identity
 *
 * @doc-lang fr
 * @brief Tableau global des identités réseau actuellement connues.
 * @description Le tableau est terminé par une entrée dont la chaîne identity est vide.
 * @see t_bunny_identity, bunny_resolve_identity
 */
extern t_bunny_identity		gl_bunny_identity[1025];

t_bunny_identity		*bunny_resolve_identity
  (t_bunny_identity		*id,
   t_bunny_network_info		in
   );


/**
 * @doc
 * @doc-symbol t_bunny_standard_command_type
 * @doc-kind enum
 * @doc-module network
 * @doc-order 600
 * @doc-since 12
 * @doc-until latest
 * @doc-level expert
 *
 * @doc-lang en
 * @brief Lists application-level standard commands handled by LibLapin.
 * @value BSCT_HEARTBEAT Legacy/application heartbeat command, independent from the internal RUDP heartbeat.
 * @value BSCT_HEARTBEAT_RESPONSE Response to a legacy/application heartbeat.
 * @value BSCT_CHALLENGE_REQUEST Request for an identity challenge.
 * @value BSCT_CHALLENGE Challenge payload.
 * @value BSCT_CHALLENGE_RESPONSE Response to a challenge.
 * @value BSCT_CHALLENGE_RESULT Result of a challenge response.
 * @value BSCT_GROUP_SEND Authenticated client request to relay a payload to its group.
 * @value BSCT_GROUP_MESSAGE Server delivery carrying canonical sender and message IDs.
 * @value BSCT_GROUP_RESULT Queue acceptance, rejection or destination failure report.
 * @value BSCT_LAST_STANDARD_COMMAND First value available for user-defined command extensions.
 * @see t_bunny_standard_command, bunny_handle_standard_command
 *
 * @doc-lang fr
 * @brief Liste les commandes applicatives standard traitées par la LibLapin.
 * @value BSCT_HEARTBEAT Commande heartbeat historique/applicative, indépendante du heartbeat interne RUDP.
 * @value BSCT_HEARTBEAT_RESPONSE Réponse à un heartbeat historique/applicatif.
 * @value BSCT_CHALLENGE_REQUEST Demande de défi d'identité.
 * @value BSCT_CHALLENGE Charge utile de défi.
 * @value BSCT_CHALLENGE_RESPONSE Réponse à un défi.
 * @value BSCT_CHALLENGE_RESULT Résultat d'une réponse de défi.
 * @value BSCT_GROUP_SEND Demande d'un client authentifié de relayer vers son groupe.
 * @value BSCT_GROUP_MESSAGE Livraison serveur avec origine et identifiant commun du message.
 * @value BSCT_GROUP_RESULT Acceptation en file, refus ou échec vers un destinataire.
 * @value BSCT_LAST_STANDARD_COMMAND Première valeur disponible pour les extensions de commandes utilisateur.
 * @see t_bunny_standard_command, bunny_handle_standard_command
 */
typedef enum			s_bunny_standard_command_type
  {
    BSCT_HEARTBEAT		= 0,
    BSCT_HEARTBEAT_RESPONSE,
    BSCT_CHALLENGE_REQUEST,
    BSCT_CHALLENGE,
    BSCT_CHALLENGE_RESPONSE,
    BSCT_CHALLENGE_RESULT,
    BSCT_LAST_STANDARD_COMMAND,
    // Keep the existing application command base (6) stable. The top 256
    // command values are reserved for standard protocol extensions.
    BSCT_GROUP_SEND		= 0x7fffff00,
    BSCT_GROUP_MESSAGE,
    BSCT_GROUP_RESULT
    // Application extensions: BSCT_LAST_STANDARD_COMMAND <= id < BSCT_GROUP_SEND.
  }				t_bunny_standard_command_type;


/**
 * @doc
 * @doc-symbol t_bunny_heartbeat_command
 * @doc-kind struct
 * @doc-module network
 * @doc-order 610
 * @doc-since 12
 * @doc-until latest
 * @doc-level expert
 *
 * @doc-lang en
 * @brief Represents a LibLapin legacy/application heartbeat command packet layout.
 * @description This low-level structure is part of the standard-command machinery and is independent from the internal RUDP heartbeat. It is normally manipulated through t_bunny_standard_command, bunny_handle_standard_command and bunny_cipher_standard_command.
 * @see t_bunny_standard_command, t_bunny_standard_command_type
 *
 * @doc-lang fr
 * @brief Représente le layout de paquet d'une commande heartbeat historique/applicative LibLapin.
 * @description Cette structure bas niveau fait partie de la mécanique des commandes standard et reste indépendante du heartbeat interne RUDP. Elle se manipule normalement via t_bunny_standard_command, bunny_handle_standard_command et bunny_cipher_standard_command.
 * @see t_bunny_standard_command, t_bunny_standard_command_type
 */
typedef struct			s_bunny_heartbeat_command
{
  uint8_t			ciphered:1; // 0
  uint32_t			command:31; // BSCT_HEARTBEAT
  float				declared_sending_date;
}				t_bunny_heartbeat_command;


/**
 * @doc
 * @doc-symbol t_bunny_heartbeat_response_command
 * @doc-kind struct
 * @doc-module network
 * @doc-order 620
 * @doc-since 12
 * @doc-until latest
 * @doc-level expert
 *
 * @doc-lang en
 * @brief Represents a LibLapin legacy/application heartbeat response command packet layout.
 * @description This low-level structure is part of the standard-command machinery and is independent from the internal RUDP heartbeat. It is normally manipulated through t_bunny_standard_command, bunny_handle_standard_command and bunny_cipher_standard_command.
 * @see t_bunny_standard_command, t_bunny_standard_command_type
 *
 * @doc-lang fr
 * @brief Représente le layout de paquet d'une réponse heartbeat historique/applicative LibLapin.
 * @description Cette structure bas niveau fait partie de la mécanique des commandes standard et reste indépendante du heartbeat interne RUDP. Elle se manipule normalement via t_bunny_standard_command, bunny_handle_standard_command et bunny_cipher_standard_command.
 * @see t_bunny_standard_command, t_bunny_standard_command_type
 */
typedef struct			s_bunny_heartbeat_response_command
{
  uint8_t			ciphered:1; // 0
  uint32_t			command:31; // BSCT_HEARTBEAT_RESPONSE
  float				declared_sending_date;
  float				original_sending_date;
}				t_bunny_heartbeat_response_command;


/**
 * @doc
 * @doc-symbol t_bunny_challenge_request_command
 * @doc-kind struct
 * @doc-module network
 * @doc-order 630
 * @doc-since 12
 * @doc-until latest
 * @doc-level expert
 *
 * @doc-lang en
 * @brief Represents a LibLapin standard identity challenge request command packet layout.
 * @description This low-level structure is part of the standard-command protocol machinery and is normally manipulated through t_bunny_standard_command, bunny_handle_standard_command and bunny_cipher_standard_command.
 * @see t_bunny_standard_command, t_bunny_standard_command_type
 *
 * @doc-lang fr
 * @brief Représente le layout de paquet d'une commande de demande de défi d’identité LibLapin.
 * @description Cette structure bas niveau fait partie de la mécanique du protocole de commandes standard et se manipule normalement via t_bunny_standard_command, bunny_handle_standard_command et bunny_cipher_standard_command.
 * @see t_bunny_standard_command, t_bunny_standard_command_type
 */
typedef struct			s_bunny_challenge_request_command
{
  uint8_t			ciphered:1; // 0
  uint32_t			command:31; // BSCT_CHALLENGE_REQUEST
  float				declared_sending_date;
  char				identity[IDENTITY_SIZE]; // Who are you?
}				t_bunny_challenge_request_command;


/**
 * @doc
 * @doc-symbol t_bunny_challenge_command
 * @doc-kind struct
 * @doc-module network
 * @doc-order 640
 * @doc-since 12
 * @doc-until latest
 * @doc-level expert
 *
 * @doc-lang en
 * @brief Represents a LibLapin standard identity challenge command packet layout.
 * @description This low-level structure is part of the standard-command protocol machinery and is normally manipulated through t_bunny_standard_command, bunny_handle_standard_command and bunny_cipher_standard_command.
 * @see t_bunny_standard_command, t_bunny_standard_command_type
 *
 * @doc-lang fr
 * @brief Représente le layout de paquet d'une commande de défi d’identité LibLapin.
 * @description Cette structure bas niveau fait partie de la mécanique du protocole de commandes standard et se manipule normalement via t_bunny_standard_command, bunny_handle_standard_command et bunny_cipher_standard_command.
 * @see t_bunny_standard_command, t_bunny_standard_command_type
 */
typedef struct			s_bunny_challenge_command
{
  uint8_t			ciphered:1; // 0
  uint32_t			command:31; // BSCT_CHALLENGE
  float				declared_sending_date;
  uint8_t			challenge[24];
}				t_bunny_challenge_command;


/**
 * @doc
 * @doc-symbol t_bunny_challenge_response_command
 * @doc-kind struct
 * @doc-module network
 * @doc-order 650
 * @doc-since 12
 * @doc-until latest
 * @doc-level expert
 *
 * @doc-lang en
 * @brief Represents a LibLapin standard identity challenge response command packet layout.
 * @description This low-level structure is part of the standard-command protocol machinery and is normally manipulated through t_bunny_standard_command, bunny_handle_standard_command and bunny_cipher_standard_command.
 * @see t_bunny_standard_command, t_bunny_standard_command_type
 *
 * @doc-lang fr
 * @brief Représente le layout de paquet d'une commande de réponse à un défi d’identité LibLapin.
 * @description Cette structure bas niveau fait partie de la mécanique du protocole de commandes standard et se manipule normalement via t_bunny_standard_command, bunny_handle_standard_command et bunny_cipher_standard_command.
 * @see t_bunny_standard_command, t_bunny_standard_command_type
 */
typedef struct			s_bunny_challenge_response_command
{
  uint8_t			ciphered:1; // 0
  uint32_t			command:31; // BSCT_CHALLENGE_RESPONSE
  float				declared_sending_date;
  uint64_t			response;
}				t_bunny_challenge_response_command;


/**
 * @doc
 * @doc-symbol t_bunny_challenge_result_command
 * @doc-kind struct
 * @doc-module network
 * @doc-order 660
 * @doc-since 12
 * @doc-until latest
 * @doc-level expert
 *
 * @doc-lang en
 * @brief Represents a LibLapin standard identity challenge result command packet layout.
 * @description This low-level structure is part of the standard-command protocol machinery and is normally manipulated through t_bunny_standard_command, bunny_handle_standard_command and bunny_cipher_standard_command.
 * @see t_bunny_standard_command, t_bunny_standard_command_type
 *
 * @doc-lang fr
 * @brief Représente le layout de paquet d'une commande de résultat de défi d’identité LibLapin.
 * @description Cette structure bas niveau fait partie de la mécanique du protocole de commandes standard et se manipule normalement via t_bunny_standard_command, bunny_handle_standard_command et bunny_cipher_standard_command.
 * @see t_bunny_standard_command, t_bunny_standard_command_type
 */
typedef struct			s_bunny_challenge_result_command
{
  uint8_t			ciphered:1; // 0
  uint32_t			command:31; // BSCT_CHALLENGE_RESULT
  float				declared_sending_date;
  uint8_t			result;
}				t_bunny_challenge_result_command;


/**
 * @doc
 * @doc-symbol t_bunny_clear_standard_command_header
 * @doc-kind struct
 * @doc-module network
 * @doc-order 680
 * @doc-since 12
 * @doc-until latest
 * @doc-level expert
 *
 * @doc-lang en
 * @brief Represents a LibLapin standard clear standard command header packet layout.
 * @description This low-level structure is part of the standard-command protocol machinery and is normally manipulated through t_bunny_standard_command, bunny_handle_standard_command and bunny_cipher_standard_command.
 * @see t_bunny_standard_command, t_bunny_standard_command_type
 *
 * @doc-lang fr
 * @brief Représente le layout de paquet d'une en-tête de commande standard non chiffrée LibLapin.
 * @description Cette structure bas niveau fait partie de la mécanique du protocole de commandes standard et se manipule normalement via t_bunny_standard_command, bunny_handle_standard_command et bunny_cipher_standard_command.
 * @see t_bunny_standard_command, t_bunny_standard_command_type
 */
typedef struct			s_bunny_clear_standard_command_header
{
  uint8_t			ciphered:1;
  uint32_t			command:31;
  float				declared_sending_date;
}				t_bunny_clear_standard_command_header;


/**
 * @doc
 * @doc-symbol t_bunny_ciphered_standard_command_header
 * @doc-kind struct
 * @doc-module network
 * @doc-order 690
 * @doc-since 12
 * @doc-until latest
 * @doc-level expert
 *
 * @doc-lang en
 * @brief Represents a LibLapin standard ciphered standard command header packet layout.
 * @description This low-level structure is part of the standard-command protocol machinery and is normally manipulated through t_bunny_standard_command, bunny_handle_standard_command and bunny_cipher_standard_command.
 * @see t_bunny_standard_command, t_bunny_standard_command_type
 *
 * @doc-lang fr
 * @brief Représente le layout de paquet d'une en-tête de commande standard chiffrée LibLapin.
 * @description Cette structure bas niveau fait partie de la mécanique du protocole de commandes standard et se manipule normalement via t_bunny_standard_command, bunny_handle_standard_command et bunny_cipher_standard_command.
 * @see t_bunny_standard_command, t_bunny_standard_command_type
 */
typedef struct			s_bunny_ciphered_standard_command_header
{
  uint8_t			ciphered:1;
  uint32_t			command:31;
  float				declared_sending_date;
  uint8_t			mask_source[8];
}				t_bunny_ciphered_standard_command_header;


/**
 * @doc
 * @doc-symbol t_bunny_standard_command
 * @doc-kind union
 * @doc-module network
 * @doc-order 700
 * @doc-since 12
 * @doc-until latest
 * @doc-level expert
 *
 * @doc-lang en
 * @brief Union representing any standard network command.
 * @description The first fields form a common header, then the union can be read through one of the specialized command structures depending on command.
 * @see t_bunny_standard_command_type, bunny_handle_standard_command, bunny_cipher_standard_command
 *
 * @doc-lang fr
 * @brief Union représentant n'importe quelle commande réseau standard.
 * @description Les premiers champs forment un en-tête commun, puis l'union peut être lue via l'une des structures spécialisées selon command.
 * @see t_bunny_standard_command_type, bunny_handle_standard_command, bunny_cipher_standard_command
 */
typedef union			u_bunny_standard_command
{
  struct {
    uint8_t			ciphered:1;
    uint32_t			command:31;
    float			declared_sending_date;
    uint8_t			mask_source[8]; // to do wide_hash(mask.secret, data_size); and then uncipher
  };
  t_bunny_heartbeat_command	heartbeat;
  t_bunny_heartbeat_response_command heartbeat_response;
  t_bunny_challenge_request_command challenge_request;
  t_bunny_challenge_command	challenge;
  t_bunny_challenge_response_command challenge_response;
  t_bunny_challenge_result_command challenge_result;
}				t_bunny_standard_command;


/**
 * @doc
 * @doc-symbol t_bunny_standard_command_handling
 * @doc-kind enum
 * @doc-module network
 * @doc-order 710
 * @doc-since 12
 * @doc-until latest
 * @doc-level expert
 *
 * @doc-lang en
 * @brief Result of standard command processing.
 * @value BSCH_FAILURE The command was standard and failed.
 * @value BSCH_TO_BE_DONE The command is not handled by LibLapin and must be handled by user code.
 * @value BSCH_SUCCESS The command was standard and was processed successfully.
 * @see bunny_handle_standard_command
 *
 * @doc-lang fr
 * @brief Résultat du traitement d'une commande standard.
 * @value BSCH_FAILURE La commande était standard et a échoué.
 * @value BSCH_TO_BE_DONE La commande n'est pas traitée par la LibLapin et doit être traitée par le code utilisateur.
 * @value BSCH_SUCCESS La commande était standard et a été traitée avec succès.
 * @see bunny_handle_standard_command
 */
typedef enum			e_bunny_standard_command_handling
  {
    BSCH_FAILURE		= -1, // Standard command was a bunny one and failed
    BSCH_TO_BE_DONE		= 0, // Standard command is to be handled by lib user
    BSCH_SUCCESS		= 1 // Standard command done. Cmd can be free
  }				t_bunny_standard_command_handling;

t_bunny_standard_command_handling bunny_handle_standard_command
  (t_bunny_identity		*id, // Server side: who's talking. Client side: me
   t_bunny_standard_command	*cmd,
   size_t			cmd_size,
   t_bunny_hash_algorithm	hash,
   t_bunny_ciphering		ciphering
   );

bool				bunny_cipher_standard_command
  (t_bunny_identity		*id, // Server side, the target. Client side: me
   t_bunny_standard_command	*cmd,
   size_t			cmd_size,
   t_bunny_hash_algorithm	hash,
   t_bunny_ciphering		ciphering
   );

/* Authenticated group relay. All administration below is local to the server.
** Bind copies a preloaded account into this connection and starts it awaiting
** authentication. Use the returned identity with the existing command handler.
** Pointers returned by bind/get are borrowed until unbind or peer closure.
** No group command creates an account or grants membership remotely.
*/
typedef uint64_t		t_bunny_participant_id;
typedef uint64_t		t_bunny_group_id;

# define			BUNNY_NETWORK_GROUP_MAX_PAYLOAD		1024
# define			BUNNY_NETWORK_GROUP_MAX_PACKET_SIZE	(56 + BUNNY_NETWORK_GROUP_MAX_PAYLOAD)
# define			BUNNY_NETWORK_MAX_GROUPS			128
# define			BUNNY_NETWORK_MAX_GROUP_MEMBERS		256

typedef enum			e_bunny_group_right
  {
    BGR_SEND			= 1,
    BGR_RECEIVE			= 2
  }				t_bunny_group_right;

typedef enum			e_bunny_group_status
  {
    BGS_ACCEPTED		= 0, /* Server processed request; queued is not a receipt ACK. */
    BGS_REJECTED		= 1, /* No delivery was attempted. */
    BGS_DELIVERY_FAILED		= 2, /* One destination failed immediately or later. */
    BGS_REPORT_FAILED		= 3, /* Server callback only: a result could not be sent. */
    BGS_QUEUED			= 4, /* Server callback only: one recipient accepted in queue. */
    BGS_SENT			= 5, /* Server callback only: one complete send. */
    BGS_ACKNOWLEDGED		= 6  /* Server callback only: recipient transport RUDP ACK. */
  }				t_bunny_group_status;

/* Decoded local views, never memcpy these structures onto the wire. */
typedef struct			s_bunny_group_message
{
  t_bunny_group_id		group;
  t_bunny_participant_id	sender;
  uint64_t			request;
  uint64_t			message;
  const void			*data; /* Borrowed from the handled packet. */
  size_t			size;
}				t_bunny_group_message;

typedef struct			s_bunny_group_result
{
  t_bunny_group_id		group;
  t_bunny_participant_id	sender;
  t_bunny_participant_id		recipient; /* Nonzero for a destination failure. */
  uint64_t			request;
  uint64_t			message;
  t_bunny_group_status		status;
  int				errno_code;
  uint32_t			recipients;
  uint32_t			queued;
}				t_bunny_group_result;

/* Server-side result observer, including failures that cannot reach the origin.
** May administer groups or close peers; must not throw. data is borrowed only
** during the callback. Wire results are returned as BSCH_TO_BE_DONE to clients.
*/
typedef void			(*t_bunny_group_response)
  (const t_bunny_group_result	*result,
   void				*data);

t_bunny_identity		*bunny_network_bind_identity
  (t_bunny_network_info		peer,
   const t_bunny_identity	*account);
t_bunny_identity		*bunny_network_get_identity(t_bunny_network_info	peer);
bool				bunny_network_unbind_identity(t_bunny_network_info	peer);
t_bunny_participant_id		bunny_network_get_participant(t_bunny_network_info	peer);

/* IDs are nonzero and are never reused during this network manager's lifetime.
** echo_sender includes the origin only when it also has BGR_RECEIVE.
** rights==0 removes a member; other values combine BGR_SEND and BGR_RECEIVE.
*/
t_bunny_group_id		bunny_network_group_create(bool			echo_sender);
bool				bunny_network_group_destroy(t_bunny_group_id	group);
bool				bunny_network_group_set_member
  (t_bunny_group_id		group,
   t_bunny_participant_id	participant,
   unsigned			rights);
void				bunny_network_set_group_response
  (t_bunny_group_response	response,
   void				*data);

/* Client side. Returns a nonzero request ID when locally queued, zero/errno on
** failure. Requires a confirmed BAS_CLIENT identity. The server chooses all
** recipients. Its result reports queue acceptance; later delivery may fail.
** ciphered applies to the relay body on every link with each peer's own secret.
** All members must use the same selected hash/cipher algorithms in their handler.
*/
uint64_t			bunny_network_group_write
  (t_bunny_identity		*identity,
   t_bunny_group_id		group,
   const void			*data,
   size_t			size,
   bool				ciphered,
   t_bunny_hash_algorithm	hash,
   t_bunny_ciphering		ciphering);

/* Call after bunny_handle_standard_command returned BSCH_TO_BE_DONE. These
** helpers accept only the matching decoded group command and check its layout.
*/
bool				bunny_network_group_read
  (const t_bunny_standard_command *command,
   size_t			size,
   t_bunny_group_message	*message);
bool				bunny_network_group_read_result
  (const t_bunny_standard_command *command,
   size_t			size,
   t_bunny_group_result		*result);

#endif	/*			__LAPIN_NETWORK_H__			*/
