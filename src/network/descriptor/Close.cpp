// Jason Brillante "Damdoshi"
// Hanged Bunny Studio 2014-2024
// EFRITS SAS 2022-2024
// Pentacle Technologie 2008-2024
//
// Bibliothèque Lapin

#include	"lapin.h"
#include	"private/network/network.hpp"

bool		network::Descriptor::Close(int error)
{
  if (fd == -1 || !active)
    return (false);

  std::set<Peer*> peers = associated_peers;
  for (auto *peer : peers)
    {
      if (peer->descriptors.size() == 1) peer->Fail(error);
      peer->DetachDescriptor(*this);
    }
  for (auto &message : outqueue)
    if (!message.control && !message.reliable_data && message.charge)
      {
        auto peer = network->peers.find(message.info);
        if (peer != network->peers.end())
          {
            network->Notify(message.info, BWS_FAILED, error, message.status, message.statusdata);
            peer->second.Finish(message.charge);
          }
      }
  associated_peers.clear();

  if (pollfd != NULL)
    {
      pollfd->fd = -1;
      pollfd->events = 0;
      pollfd->revents = 0;
    }
  close(fd);
  fd = -1;
  active = false;
  doomed = connecting = listening = false;
  wcursor = 0;
  outqueue.clear();

  if (inbuffer)
    bunny_free(inbuffer);
  inbuffer = NULL;
  inbuffer_size = 0;
  rcursor = 0;
  spdbuffer = NULL;

  // On réarrange la taille du tableau si :
  //	- Il n'y a plus rien à lire (Sinon on le fera dans GetMessage)
  //    - Que le descriptor n'est plus actif
  //	- Que c'est l'élément le plus à droit du tableau
  if (!active && inqueue.empty() && network != NULL && network->nbr == position + 1)
    for (int i = position; i >= 0 && !network->descriptors[i].active && network->descriptors[i].inqueue.empty(); --i)
      network->nbr -= 1;

  return (true);
}



