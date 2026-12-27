/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file engine_cmd.h Command definitions related to engines. */

#ifndef ENGINE_CMD_H
#define ENGINE_CMD_H

#include "command_type.h"
#include "company_type.h"
#include "engine_type.h"

/** The vehicles that are to be hidden, or shown again. */
struct SetVehiclesVisibilityCmdData final : public CommandPayloadSerialisable<SetVehiclesVisibilityCmdData> {
	static constexpr bool HasStringSanitiser = false;
	static constexpr size_t MAX_ENGINES = 4096; ///< A player with more of them sends more than one command.

	bool hide = false;             ///< Whether they are to be hidden.
	std::vector<EngineID> engines; ///< The vehicles.

	void SerialisePayload(BufferSerialisationRef buffer) const;
	bool Deserialise(DeserialisationBuffer &buffer, StringValidationSettings default_string_validation);
	void FormatDebugSummary(format_target &output) const;
};

DEF_CMD_TUPLE_NT(Commands::WantEnginePreview,    CmdWantEnginePreview,            {}, CommandType::VehicleManagement, CmdDataT<EngineID>)
DEF_CMD_TUPLE_NT(Commands::EngineControl,        CmdEngineCtrl,            CMD_DEITY, CommandType::VehicleManagement, CmdDataT<EngineID, CompanyID, bool>)
DEF_CMD_TUPLE_NT(Commands::RenameEngine,         CmdRenameEngine,         CMD_SERVER, CommandType::OtherManagement,   CmdDataT<EngineID, std::string>)
DEF_CMD_TUPLE_NT(Commands::SetVehicleVisibility, CmdSetVehicleVisibility,         {}, CommandType::CompanySetting,    CmdDataT<EngineID, bool>)
DEF_CMD_DIRECT_NT(Commands::SetVehiclesVisibility, CmdSetVehiclesVisibility,      {}, CommandType::CompanySetting,    SetVehiclesVisibilityCmdData)

#endif /* ENGINE_CMD_H */
