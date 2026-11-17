// Jason Brillante "Damdoshi"
// Hanged Bunny Studio 2014-2025
//
// Bibliotheque Lapin

#include "lapin_private.h"
#include "private/network/authentication.hpp"

/**
 * @doc
 * @doc-symbol bunny_cipher_standard_command
 * @doc-kind function
 * @doc-module network
 * @doc-order 730
 * @doc-since 12
 * @doc-until latest
 * @doc-level expert
 *
 * @doc-lang en
 * @brief Applies LibLapin standard-command ciphering in place.
 * @param id Identity context. Server side, this is the target peer; client side, this is the local identity.
 * @param cmd Command buffer to cipher.
 * @param cmd_size Command size in bytes.
 * @param hash Hash algorithm used to derive command masks.
 * @param ciphering Ciphering algorithm to apply.
 * @return-success Returns true if the command was ciphered.
 * @return-failure Returns false on error.
 * @see t_bunny_standard_command, bunny_handle_standard_command
 *
 * @doc-lang fr
 * @brief Applique sur place le chiffrement des commandes standard LibLapin.
 * @param id Contexte d'identité. Côté serveur, c'est le pair cible ; côté client, c'est l'identité locale.
 * @param cmd Tampon de commande à chiffrer.
 * @param cmd_size Taille de la commande en octets.
 * @param hash Algorithme de hachage utilisé pour dériver les masques de commande.
 * @param ciphering Algorithme de chiffrement à appliquer.
 * @return-success Renvoie true si la commande a été chiffrée.
 * @return-failure Renvoie false en cas d'erreur.
 * @see t_bunny_standard_command, bunny_handle_standard_command
 */
bool		bunny_cipher_standard_command(t_bunny_identity			*identity,
					      t_bunny_standard_command		*command,
					      size_t				size,
					      t_bunny_hash_algorithm		hash,
					      t_bunny_ciphering			ciphering)
{
  const size_t	prefix = sizeof(t_bunny_clear_standard_command_header);
  const size_t	offset = sizeof(t_bunny_ciphered_standard_command_header);
  
  if (identity == nullptr || command == nullptr || size < prefix || size > BUNNY_NETWORK_MAXIMUM_PACKET_SIZE)
    {
      errno = EINVAL;
      return (false);
    }
  if (command->command <= BSCT_CHALLENGE_RESULT)
    {
      if (command->ciphered)
	{
	  errno = EINVAL;
	  return (false);
	}
      return (true);
    }
  if ((int)hash < 0
      || (int)ciphering < 0
      || (hash >= BH_CUSTOM && gl_bunny_my_hash == nullptr)
      || (ciphering >= BS_CUSTOM && gl_bunny_my_cipher == nullptr))
    {
      errno = EINVAL;
      return (false);
    }
  if (size < offset || command->ciphered)
    {
      errno = EINVAL;
      return (false);
    }
  if (!network::RandomBytes(command->mask_source, sizeof(command->mask_source)))
    return (false);
  const size_t	payload = size - offset;

  if (payload)
    {
      auto	*mask = network::CommandMask(*identity, command->mask_source, payload, hash);
      
      if (mask == nullptr)
	return (false);
      bunny_cipher_data((char*)command + offset, payload, ciphering, mask);
      network::ReleaseMask(mask);
    }
  command->ciphered = 1;
  return (true);
}

