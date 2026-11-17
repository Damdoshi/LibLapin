#include		"lapin.h"
#include		"private/network/group.hpp"
#include		<array>
#include		<cerrno>
#include		<cstring>
#include		<iostream>
#include		<stdexcept>
#include		<vector>

#define CHECK(x)                                                        \
  do                                                                     \
    {                                                                    \
      if (!(x))                                                          \
        throw std::runtime_error(std::string("line ") +                   \
                                 std::to_string(__LINE__) + ": " #x);    \
    }                                                                    \
  while (0)

static std::vector<unsigned char>	written;
static double		now = 100;
static bool		write_ok = true;
// This isolated test exercises the handshake and ciphers; real group routing
// and transports are covered by group_regression.cpp.
t_bunny_standard_command_handling network::HandleGroupCommand(t_bunny_identity*,
							      t_bunny_standard_command*,
							      size_t,
							      bool,
							      t_bunny_hash_algorithm,
							      t_bunny_ciphering)
{
  errno = EACCES;
  return (BSCH_FAILURE);
}

extern "C"
t_bunny_time			bunny_get_time()
{
  return ((t_bunny_time)(now * 1e9));
}

extern "C"
bool				bunny_network_writec(t_bunny_network_info,
						     const void	*bytes,
						     size_t	size,
						     t_bunny_written,
						     void*)
{
  if (!write_ok)
    {
      errno = ENOBUFS;
      return (false);
    }
  written.assign((const unsigned char*)bytes, (const unsigned char*)bytes + size);
  return (true);
}

static t_bunny_identity		account(t_bunny_authentication_side	side = BAS_SERVER,
					const char			*secret = "test-shared-secret")
{
  t_bunny_identity	id{};
  std::strcpy(id.identity, "demo");
  std::strcpy(id.secret, secret);
  id.auth_side = side;
  id.validated = BIS_AWAITING_CONFIRMATION;
  return (id);
}

static t_bunny_standard_command	packet()
{
  t_bunny_standard_command	message{};
  CHECK(written.size() <= sizeof(message));
  std::memcpy(&message, written.data(), written.size());
  return (message);
}

static auto			handle(t_bunny_identity		&id,
				       t_bunny_standard_command	&message,
				       size_t			size)
{
  return (bunny_handle_standard_command(&id, &message, size, BH_DJB2, BS_XOR));
}

static t_bunny_standard_command	issue(t_bunny_identity &server)
{
  t_bunny_standard_command	request{};
  request.challenge_request.command = BSCT_CHALLENGE_REQUEST;
  std::strcpy(request.challenge_request.identity, "demo");
  CHECK(handle(server, request, sizeof(request.challenge_request)) == BSCH_SUCCESS);
  CHECK(server.auth_phase == BAP_WAIT_RESPONSE);
  return (packet());
}

static void			roundtrip(bool correct_secret)
{
  auto			server = account();
  auto			client = account(BAS_CLIENT, correct_secret ? "test-shared-secret" : "incorrect");
  auto			challenge = issue(server);
  CHECK(handle(client, challenge, sizeof(challenge.challenge)) == BSCH_SUCCESS);
  CHECK(client.auth_phase == BAP_WAIT_RESULT);
  auto			response = packet();
  CHECK(handle(server, response, sizeof(response.challenge_response)) == BSCH_SUCCESS);
  CHECK(server.validated == (correct_secret ? BIS_IDENTITY_CONFIRMED : BIS_IDENTITY_REFUSED));
  CHECK(server.auth_phase == BAP_IDLE && server.last_challenge == 0);
  auto			result = packet();
  CHECK(handle(client, result, sizeof(result.challenge_result)) == BSCH_SUCCESS);
  CHECK(client.validated == server.validated && client.auth_phase == BAP_IDLE);
  CHECK(handle(server, response, sizeof(response.challenge_response)) == BSCH_FAILURE);
}

static void			roles_and_pending()
{
  auto			server = account();
  auto			client = account(BAS_CLIENT);
  t_bunny_standard_command	result{};
  result.challenge_result.command = BSCT_CHALLENGE_RESULT;
  result.challenge_result.result = 1;
  CHECK(handle(server, result, sizeof(result.challenge_result)) == BSCH_FAILURE);
  CHECK(server.validated != BIS_IDENTITY_CONFIRMED && errno == EACCES);
  CHECK(handle(client, result, sizeof(result.challenge_result)) == BSCH_FAILURE);
  t_bunny_standard_command	response{};
  response.challenge_response.command = BSCT_CHALLENGE_RESPONSE;
  CHECK(handle(server, response, sizeof(response.challenge_response)) == BSCH_FAILURE);
  auto			challenge = issue(server);
  const auto		expected = server.last_challenge;
  CHECK(handle(server, result, sizeof(result.challenge_result)) == BSCH_FAILURE);
  CHECK(server.last_challenge == expected && server.auth_phase == BAP_WAIT_RESPONSE);
  CHECK(handle(server, challenge, sizeof(challenge.challenge)) == BSCH_FAILURE);
  CHECK(handle(client, challenge, sizeof(challenge.challenge)) == BSCH_SUCCESS);
  CHECK(handle(client, challenge, sizeof(challenge.challenge)) == BSCH_FAILURE);
  CHECK(handle(client, response, sizeof(response.challenge_response)) == BSCH_FAILURE);
}

static void			deadlines_and_names()
{
  auto			server = account();
  auto			client = account(BAS_CLIENT);
  auto			challenge = issue(server);
  CHECK(handle(client, challenge, sizeof(challenge.challenge)) == BSCH_SUCCESS);
  auto			response = packet();
  now += 11;
  CHECK(handle(server, response, sizeof(response.challenge_response)) == BSCH_FAILURE && errno == ETIMEDOUT);
  CHECK(server.validated == BIS_IDENTITY_REFUSED && server.auth_phase == BAP_IDLE);
  t_bunny_standard_command	result{};
  result.challenge_result.command = BSCT_CHALLENGE_RESULT;
  result.challenge_result.result = 1;
  CHECK(handle(client, result, sizeof(result.challenge_result)) == BSCH_FAILURE && errno == ETIMEDOUT);
  CHECK(client.validated == BIS_IDENTITY_REFUSED);
  server = account();
  t_bunny_standard_command	request{};
  request.challenge_request.command = BSCT_CHALLENGE_REQUEST;
  std::strcpy(request.challenge_request.identity, "someone_else");
  CHECK(handle(server, request, sizeof(request.challenge_request)) == BSCH_FAILURE);
  CHECK(std::strcmp(server.identity, "demo") == 0);
  std::strcpy(request.challenge_request.identity, "DEMO");
  CHECK(handle(server, request, sizeof(request.challenge_request)) == BSCH_SUCCESS);
  CHECK(std::strcmp(server.identity, "demo") == 0);
}

static void			bounds()
{
  const size_t sizes[] = {sizeof(t_bunny_heartbeat_command), sizeof(t_bunny_heartbeat_response_command),
    sizeof(t_bunny_challenge_request_command), sizeof(t_bunny_challenge_command),
    sizeof(t_bunny_challenge_response_command), sizeof(t_bunny_challenge_result_command)};
  auto			id = account();
  for (unsigned type = 0; type <= BSCT_CHALLENGE_RESULT; ++type)
    {
      t_bunny_standard_command	full{};
      full.command = type;
      for (size_t size = 0; size < sizes[type]; ++size)
	{
	  std::vector<unsigned char> short_message(size);
	  if (size)
	    std::memcpy(short_message.data(), &full, size);
	  CHECK(bunny_handle_standard_command(&id, (t_bunny_standard_command*)short_message.data(), size, BH_DJB2, BS_XOR) == BSCH_FAILURE);
	}
      CHECK(handle(id, full, sizes[type] + 1) == BSCH_FAILURE);
    }
  CHECK(bunny_handle_standard_command(nullptr, nullptr, 0, BH_DJB2, BS_XOR) == BSCH_FAILURE);
  t_bunny_standard_command	message{};
  message.command = BSCT_LAST_STANDARD_COMMAND;
  CHECK(!bunny_cipher_standard_command(&id, &message, 7, BH_DJB2, BS_XOR));
  CHECK(!bunny_cipher_standard_command(&id, &message, 12, BH_DJB2, BS_XOR));
}

static void			clear_commands()
{
  auto			id = account();
  t_bunny_standard_command	challenge{};
  challenge.challenge.command = BSCT_CHALLENGE;
  challenge.challenge.challenge[0] = 42;
  const auto		original = challenge;
  CHECK(bunny_cipher_standard_command(&id, &challenge, sizeof(challenge.challenge), BH_DJB2, BS_XOR));
  CHECK(!std::memcmp(&original, &challenge, sizeof(challenge)));
  CHECK(bunny_cipher_standard_command(&id, &challenge, sizeof(challenge.challenge), BH_CUSTOM, BS_CUSTOM));
  CHECK(!std::memcmp(&original, &challenge, sizeof(challenge)));
  struct		Custom
  {
    t_bunny_clear_standard_command_header	header;
    char		data[8];
  }
  plain{};
  plain.header.command = BSCT_LAST_STANDARD_COMMAND + 1;
  std::memcpy(plain.data, "example", 8);
  auto			copy = plain;
  CHECK(bunny_handle_standard_command(&id, (t_bunny_standard_command*) &plain, sizeof(plain), BH_DJB2, BS_XOR) == BSCH_TO_BE_DONE);
  CHECK(!std::memcmp(&plain, &copy, sizeof(plain)));
  CHECK(bunny_handle_standard_command(&id, (t_bunny_standard_command*) &plain, sizeof(plain), BH_CUSTOM, BS_CUSTOM) == BSCH_TO_BE_DONE);
  CHECK(!std::memcmp(&plain, &copy, sizeof(plain)));
}

static void			cipher_roundtrip()
{
  auto			id = account();
  for (unsigned hash = 0; hash < BH_CUSTOM; ++hash)
    for (unsigned mode = 0; mode < BS_CUSTOM; ++mode)
      for (size_t length : {size_t(0), size_t(1), size_t(2), size_t(3), size_t(7), size_t(8), size_t(9), size_t(95), size_t(96), size_t(97)})
	{
	  const size_t		size = sizeof(t_bunny_ciphered_standard_command_header) + length;
	  std::vector<unsigned char> storage(size);
	  auto			*message = (t_bunny_standard_command*)storage.data();
	  message->command = BSCT_LAST_STANDARD_COMMAND + 1;
	  for (size_t i = 0; i < length; ++i)
	    storage[sizeof(t_bunny_ciphered_standard_command_header) + i] = (unsigned char)i;
	  const auto		original = storage;
	  CHECK(bunny_cipher_standard_command(&id, message, size, (t_bunny_hash_algorithm)hash, (t_bunny_ciphering)mode));
	  CHECK(message->ciphered);
	  CHECK(!bunny_cipher_standard_command(&id, message, size, (t_bunny_hash_algorithm)hash, (t_bunny_ciphering)mode));
	  CHECK(bunny_handle_standard_command(&id, message, size, (t_bunny_hash_algorithm)hash, (t_bunny_ciphering)mode) == BSCH_TO_BE_DONE);
	  CHECK(storage == original);
	}
}

static void			xor_uses_the_mask()
{
  auto			id = account();
  struct		Custom
  {
    t_bunny_ciphered_standard_command_header	header;
    unsigned char	data[64];
  }
  message{};
  message.header.command = BSCT_LAST_STANDARD_COMMAND + 1;
  for (size_t i = 0; i < sizeof(message.data); ++i)
    message.data[i] = (unsigned char)(i * 3);
  const auto		original = message;
  CHECK(bunny_cipher_standard_command(&id, (t_bunny_standard_command*) &message, sizeof(message), BH_DJB2, BS_XOR));
  unsigned char		seed[IDENTITY_SECRET_SIZE + 8], mask[sizeof(message.data)];
  std::memcpy(seed, id.secret, IDENTITY_SECRET_SIZE);
  std::memcpy(seed + IDENTITY_SECRET_SIZE, message.header.mask_source, 8);
  bunny_wide_hash(BH_DJB2, seed, sizeof(seed), mask, sizeof(mask));
  for (size_t i = 0; i < sizeof(mask); ++i)
    CHECK(message.data[i] == (unsigned char)(original.data[i] ^ mask[i]));
}

static void			send_failure()
{
  auto			server = account();
  auto			client = account(BAS_CLIENT);
  auto			challenge = issue(server);
  CHECK(handle(client, challenge, sizeof(challenge.challenge)) == BSCH_SUCCESS);
  auto			response = packet();
  write_ok = false;
  CHECK(handle(server, response, sizeof(response.challenge_response)) == BSCH_FAILURE);
  CHECK(server.validated == BIS_IDENTITY_REFUSED && server.auth_phase == BAP_IDLE);
  write_ok = true;
}

int				main()
{
  try
    {
      roundtrip(true);
      roundtrip(false);
      std::cout << "PASS: existing handshake accepts the correct secret and rejects a wrong secret\n";
      roles_and_pending();
      std::cout << "PASS: server rejects RESULT, client requires a pending exchange, proofs are single use\n";
      deadlines_and_names();
      std::cout << "PASS: proof deadlines and preloaded account identity\n";
      bounds();
      std::cout << "PASS: truncated standard commands and cipher headers are rejected\n";
      clear_commands();
      std::cout << "PASS: explicitly clear commands remain clear and unchanged\n";
      cipher_roundtrip();
      std::cout << "PASS: legacy cipher roundtrips across all built-in hashes and ciphers\n";
      xor_uses_the_mask();
      std::cout << "PASS: XOR uses the generated mask rather than the raw account secret\n";
      send_failure();
      std::cout << "PASS: failed result delivery cannot leave the server identity confirmed\n";
    }
  catch (const std::exception & error)
    {
      std::cerr << "FAIL: " << error.what() << '\n';
      return (1);
    }
}
