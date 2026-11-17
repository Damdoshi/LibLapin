// Jason Brillante "Damdoshi"
// Hanged Bunny Studio 2014-2024
// EFRITS SAS 2022-2024
// Pentacle Technologie 2008-2024
//
// Bibliothèque Lapin

#include		<poll.h>
#include		"lapin.h"
#include		"private/network/network.hpp"

void			Network::Descriptor::Doom(void)
{
  doomed = true;
  bool pending = false;
  for (auto *peer : associated_peers)
    {
      peer->doomed = true;
      pending = pending || peer->queued_messages != 0;
    }
  if (pollfd != NULL)
    {
      // RUDP must keep reading ACKs while accepted writes are draining.
      if (!pending || listening) pollfd->events &= ~POLLIN;
      if (outqueue.empty() && !connecting) pollfd->events &= ~POLLOUT;
    }
}

