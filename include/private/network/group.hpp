#ifndef				__LAPIN_NETWORK_GROUP_HPP__
# define			__LAPIN_NETWORK_GROUP_HPP__
# include			<map>
# include			<cstdint>

class				Network;
namespace			network
{
  inline bool			IsGroupCommand(uint32_t		command)
  {
    return (command >= BSCT_GROUP_SEND);
  }

  struct			Group
  {
    bool			echo_sender = false;
    std::map<t_bunny_participant_id, unsigned>
				members;
  };

  struct			GroupDelivery
  {
    Network			*owner = nullptr;
    t_bunny_group_result	result{};
    bool			reliable = false;
    bool			ciphered = false;
    bool			report = false;
    t_bunny_hash_algorithm	hash = BH_DJB2;
    t_bunny_ciphering		cipher = BS_XOR;
  };

  t_bunny_standard_command_handling HandleGroupCommand
    (t_bunny_identity		*,
     t_bunny_standard_command	*,
     size_t,
     bool,
     t_bunny_hash_algorithm,
     t_bunny_ciphering);
}

#endif	//			__LAPIN_NETWORK_GROUP_HPP__
