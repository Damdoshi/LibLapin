// Jason Brillante "Damdoshi"
// Hanged Bunny Studio 2014-2024
// EFRITS SAS 2022-2024
// Pentacle Technologie 2008-2024
//
// Bibliothèque Lapin

#include		"lapin_private.h"

Network::Network(void)
  : descriptors({*this}),
    nbr(0)
{
  for (size_t i = 0; i < descriptors.size(); ++i)
    {
      descriptors[i].network = this;
      descriptors[i].pollfd = &pollfd[i];
      descriptors[i].position = i;
    }
  memset(pollfd, 0, sizeof(pollfd));
  for (size_t i = 0; i < NBRCELL(pollfd); ++i)
    pollfd[i].fd = -1;
}

Network::~Network(void)
{
  destroying = true;
  for (auto &desc : descriptors) desc.Close();
  peers.clear();
}

