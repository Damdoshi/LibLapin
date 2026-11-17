// LibLapin standard-command helpers. No cryptographic library dependency.
#ifndef				__LAPIN_NETWORK_AUTHENTICATION_HPP__
# define			__LAPIN_NETWORK_AUTHENTICATION_HPP__
# include			"lapin.h"
# include			<cerrno>
# include			<cstring>
# include			<fcntl.h>
# include			<unistd.h>
# if defined(__linux__)
#  include			<sys/random.h>
# endif

namespace			network
{
  inline void			Wipe(void			*memory,
				     size_t			size)
  {
    volatile unsigned char	*bytes = (volatile unsigned char*)memory;

    while (size--)
      *bytes++ = 0;
  }

  inline bool			RandomBytes(void		*memory,
					    size_t		size)
  {
    unsigned char		*output = (unsigned char*)memory;
# if !defined(__linux__)
    const int			descriptor = open("/dev/urandom", O_RDONLY);

    if (descriptor == -1)
      return (false);
# endif

    while (size)
      {
# if defined(__linux__)
	const ssize_t		count = getrandom(output, size, GRND_NONBLOCK);
# else
	const ssize_t		count = read(descriptor, output, size);
# endif

	if (count > 0)
	  {
	    output += count;
	    size -= count;
	    continue;
	  }
	if (count == -1 && errno == EINTR)
	  continue;
	const int		error = count == 0 ? EIO : errno;

# if !defined(__linux__)
	close(descriptor);
# endif
	errno = error;
	return (false);
      }
# if !defined(__linux__)
    close(descriptor);
# endif
    return (true);
  }

  // Repairs the legacy mask wiring; this deliberately does not turn the weak
  // hash/cipher module into authenticated encryption.
  inline t_bunny_cipher_key	*CommandMask(const t_bunny_identity	&identity,
					     const uint8_t		source[8],
					     size_t			size,
					     t_bunny_hash_algorithm	hash)
  {
    if (size == 0)
      return (nullptr);
    // The legacy shaker reads 16-bit key words, including for odd payloads.
    const size_t		key_size = (size + 1) & ~size_t(1);
    auto			*key = (t_bunny_cipher_key*)bunny_malloc(sizeof(t_bunny_cipher_key) + key_size);

    if (key == nullptr)
      {
	errno = ENOMEM;
	return (nullptr);
      }
    key->length = (int32_t)key_size;
    unsigned char		seed[IDENTITY_SECRET_SIZE + 8];

    memcpy(seed, identity.secret, IDENTITY_SECRET_SIZE);
    memcpy(seed + IDENTITY_SECRET_SIZE, source, 8);
    bunny_wide_hash(hash, seed, sizeof(seed), key->key, key_size);
    Wipe(seed, sizeof(seed));
    return (key);
  }

  inline void			ReleaseMask(t_bunny_cipher_key	*key)
  {
    if (key == nullptr)
      return;
    Wipe(key, sizeof(t_bunny_cipher_key) + key->length);
    bunny_free(key);
  }
}

#endif	//			__LAPIN_NETWORK_AUTHENTICATION_HPP__
