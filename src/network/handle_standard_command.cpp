// Jason Brillante "Damdoshi"
// Hanged Bunny Studio 2014-2025
//
// Bibliotheque Lapin

#include		"lapin_private.h"
#include		"private/network/authentication.hpp"
#include		"private/network/group.hpp"
#include		<cmath>
#include		<cstring>
#include		<strings.h>

namespace
{
  t_bunny_standard_command_handling failure(int error)
  {
    errno = error;
    return (BSCH_FAILURE);
  }

  bool				pending_expired(const t_bunny_identity	&identity,
						double			now)
  {
    const double	timeout = identity.auth_timeout > 0 ? identity.auth_timeout : 10.0;
    return (now - identity.auth_started_at >= timeout);
  }

  void				finish_challenge(t_bunny_identity &identity)
  {
    identity.auth_phase = BAP_IDLE;
    identity.auth_started_at = 0;
    identity.last_challenge = 0;
  }

  bool				uncipher(t_bunny_identity		&identity,
					 t_bunny_standard_command	&command,
					 size_t				size,
					 t_bunny_hash_algorithm		hash,
					 t_bunny_ciphering		ciphering)
  {
    if (!command.ciphered)
      return (true);
    if ((int)hash < 0 || (int)ciphering < 0 ||
	(hash >= BH_CUSTOM && gl_bunny_my_hash == nullptr) ||
	(ciphering >= BS_CUSTOM && gl_bunny_my_uncipher == nullptr))
      {
	errno = EINVAL;
	return (false);
      }
    const size_t	offset = sizeof(t_bunny_ciphered_standard_command_header);
    if (size < offset || command.command <= BSCT_CHALLENGE_RESULT)
      {
	errno = EINVAL;
	return (false);
      }
    const size_t	payload = size - offset;
    if (payload)
      {
	auto		*mask = network::CommandMask(identity, command.mask_source, payload, hash);
	if (mask == nullptr)
	  return (false);
	bunny_uncipher_data((char*)&command + offset, payload, ciphering, mask);
	network::ReleaseMask(mask);
      }
    command.ciphered = 0;
    memset(command.mask_source, 0, sizeof(command.mask_source));
    return (true);
  }
}

/**
 * @doc
 * @doc-symbol bunny_handle_standard_command
 * @doc-kind function
 * @doc-module network
 * @doc-order 720
 * @doc-since 12
 * @doc-until latest
 * @doc-level expert
 *
 * @doc-lang en
 * @brief Handles a LibLapin standard network command when possible.
 * @param id Identity context. Server side, this is the speaking peer; client side, this is the local identity.
 * @param cmd Command buffer to inspect and possibly handle.
 * @param cmd_size Command size in bytes.
 * @param hash Hash algorithm used for challenge responses.
 * @param ciphering Ciphering mode used by command handling.
 * @return-success Returns BSCH_SUCCESS if the command was handled, BSCH_TO_BE_DONE if user code must handle it, or BSCH_FAILURE on failure.
 * @see t_bunny_standard_command, t_bunny_standard_command_handling, bunny_cipher_standard_command
 *
 * @doc-lang fr
 * @brief Traite une commande réseau standard LibLapin lorsque c'est possible.
 * @param id Contexte d'identité. Côté serveur, c'est le pair qui parle ; côté client, c'est l'identité locale.
 * @param cmd Tampon de commande à inspecter et éventuellement traiter.
 * @param cmd_size Taille de la commande en octets.
 * @param hash Algorithme de hachage utilisé pour les réponses aux défis.
 * @param ciphering Mode de chiffrement utilisé par le traitement de commande.
 * @return-success Renvoie BSCH_SUCCESS si la commande a été traitée, BSCH_TO_BE_DONE si le code utilisateur doit la traiter, ou BSCH_FAILURE en cas d'échec.
 * @see t_bunny_standard_command, t_bunny_standard_command_handling, bunny_cipher_standard_command
 */
t_bunny_standard_command_handling bunny_handle_standard_command
  (t_bunny_identity		*identity,
   t_bunny_standard_command	*command,
   size_t			size,
   t_bunny_hash_algorithm	hash,
   t_bunny_ciphering		ciphering)
{
  if (identity == nullptr || command == nullptr ||
      size < sizeof(t_bunny_clear_standard_command_header) ||
      size > BUNNY_NETWORK_MAXIMUM_PACKET_SIZE)
    return (failure(EINVAL));
  if (identity->auth_side != BAS_SERVER && identity->auth_side != BAS_CLIENT)
    return (failure(EINVAL));

  if (command->command <= BSCT_CHALLENGE_RESULT)
    {
      static const size_t	sizes[BSCT_CHALLENGE_RESULT + 1] =
	{
	  sizeof(t_bunny_heartbeat_command),
	  sizeof(t_bunny_heartbeat_response_command),
	  sizeof(t_bunny_challenge_request_command),
	  sizeof(t_bunny_challenge_command),
	  sizeof(t_bunny_challenge_response_command),
	  sizeof(t_bunny_challenge_result_command)
	};

      if (command->ciphered || size != sizes[command->command])
	return (failure(EINVAL));
    }
  else if (network::IsGroupCommand(command->command))
    {
      if (identity->validated != BIS_IDENTITY_CONFIRMED)
	return (failure(EACCES));
      const bool	ciphered = command->ciphered;
      if (!uncipher(*identity, *command, size, hash, ciphering))
	return (BSCH_FAILURE);
      return (network::HandleGroupCommand(identity, command, size, ciphered, hash, ciphering));
    }
  else
    {
      if (!uncipher(*identity, *command, size, hash, ciphering))
	return (BSCH_FAILURE);
      identity->last_exchange = bunny_get_time() / 1e9;
      return (BSCH_TO_BE_DONE);
    }

  const double		now = bunny_get_time() / 1e9;
  if ((command->command == BSCT_CHALLENGE_REQUEST || command->command == BSCT_CHALLENGE) &&
      ((int)hash < 0 || (hash >= BH_CUSTOM && gl_bunny_my_hash == nullptr)))
    return (failure(EINVAL));
  switch (command->command)
    {
    case BSCT_HEARTBEAT:
      {
	t_bunny_heartbeat_response_command	response =
	  {
	    0, BSCT_HEARTBEAT_RESPONSE, (float)now, command->heartbeat.declared_sending_date
	  };

	if (!bunny_network_write(identity->info, &response, sizeof(response)))
	  return (BSCH_FAILURE);
	break;
      }
    case BSCT_HEARTBEAT_RESPONSE:
      {
	const float	start = command->heartbeat_response.original_sending_date;
	const float	middle = command->heartbeat_response.declared_sending_date;
	const float	end = (float)now;
	if (!std::isfinite(start) || !std::isfinite(middle) || start > end)
	  return (failure(EINVAL));
	const float	half = (end - start) / 2;
	identity->usual_delay = half;
	identity->estimated_clock_difference = (middle - start) - half;
	break;
      }
    case BSCT_CHALLENGE_REQUEST:
      {
	if (identity->auth_side != BAS_SERVER)
	  return (failure(EACCES));
	const char	*name = command->challenge_request.identity;
	if (memchr(name, 0, IDENTITY_SIZE) == nullptr ||
	    memchr(identity->identity, 0, IDENTITY_SIZE) == nullptr ||
	    identity->identity[0] == 0 || strcasecmp(name, identity->identity) != 0)
	  return (failure(EACCES));
	t_bunny_challenge_command	response = {0, BSCT_CHALLENGE, (float)now, {}};
	if (!network::RandomBytes(response.challenge, sizeof(response.challenge)))
	  return (BSCH_FAILURE);
	unsigned char	input[IDENTITY_SECRET_SIZE + sizeof(response.challenge)];
	memcpy(input, identity->secret, IDENTITY_SECRET_SIZE);
	memcpy(input + IDENTITY_SECRET_SIZE, response.challenge, sizeof(response.challenge));
	const auto	expected = bunny_hash(hash, input, sizeof(input));
	network::Wipe(input, sizeof(input));
	if (!bunny_network_write(identity->info, &response, sizeof(response)))
	  return (BSCH_FAILURE);
	identity->validated = BIS_AWAITING_CONFIRMATION;
	identity->last_challenge = expected;
	identity->auth_started_at = now;
	identity->auth_phase = BAP_WAIT_RESPONSE;
	break;
      }
    case BSCT_CHALLENGE:
      {
	if (identity->auth_side != BAS_CLIENT || identity->auth_phase != BAP_IDLE ||
	    identity->validated != BIS_AWAITING_CONFIRMATION)
	  return (failure(EACCES));
	t_bunny_challenge_response_command	response = {0, BSCT_CHALLENGE_RESPONSE, (float)now, 0};
	unsigned char	input[IDENTITY_SECRET_SIZE + sizeof(command->challenge.challenge)];
	memcpy(input, identity->secret, IDENTITY_SECRET_SIZE);
	memcpy(input + IDENTITY_SECRET_SIZE,
	       command->challenge.challenge,
	       sizeof(command->challenge.challenge));
	response.response = bunny_hash(hash, input, sizeof(input));
	network::Wipe(input, sizeof(input));
	if (!bunny_network_write(identity->info, &response, sizeof(response)))
	  return (BSCH_FAILURE);
	identity->auth_started_at = now;
	identity->auth_phase = BAP_WAIT_RESULT;
	break;
      }
    case BSCT_CHALLENGE_RESPONSE:
      {
	if (identity->auth_side != BAS_SERVER || identity->auth_phase != BAP_WAIT_RESPONSE ||
	    identity->validated != BIS_AWAITING_CONFIRMATION)
	  return (failure(EACCES));
	if (pending_expired(*identity, now))
	  {
	    identity->validated = BIS_IDENTITY_REFUSED;
	    finish_challenge(*identity);
	    return (failure(ETIMEDOUT));
	  }
	const bool	accepted = identity->last_challenge == command->challenge_response.response;
	identity->validated = accepted ? BIS_IDENTITY_CONFIRMED : BIS_IDENTITY_REFUSED;
	finish_challenge(*identity);
	t_bunny_challenge_result_command response = {0, BSCT_CHALLENGE_RESULT, (float)now, (uint8_t)accepted};
	if (!bunny_network_write(identity->info, &response, sizeof(response)))
	  {
	    identity->validated = BIS_IDENTITY_REFUSED;
	    return (BSCH_FAILURE);
	  }
	break;
      }
    case BSCT_CHALLENGE_RESULT:
      {
	if (identity->auth_side != BAS_CLIENT || identity->auth_phase != BAP_WAIT_RESULT ||
	    identity->validated != BIS_AWAITING_CONFIRMATION)
	  return (failure(EACCES));
	if (pending_expired(*identity, now))
	  {
	    identity->validated = BIS_IDENTITY_REFUSED;
	    finish_challenge(*identity);
	    return (failure(ETIMEDOUT));
	  }
	if (command->challenge_result.result > 1)
	  return (failure(EINVAL));
	identity->validated = command->challenge_result.result ? BIS_IDENTITY_CONFIRMED : BIS_IDENTITY_REFUSED;
	finish_challenge(*identity);
	break;
      }
    default:
      return (failure(EINVAL));
    }
  identity->last_exchange = now;
  return (BSCH_SUCCESS);
}
