// Jason Brillante "Damdoshi"
// Hanged Bunny Studio 2014-2024
// EFRITS SAS 2022-2024
// Pentacle Technologie 2008-2024
//
// Bibliothèque Lapin

#include "lapin_private.h"

int Network::GetSendingPacketCount(void) const
{
  // Logical application requests: queued, partially sent, or awaiting RUDP ACK.
  return (int)outgoing_messages;
}
