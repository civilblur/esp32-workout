#pragma once

#include <string>

#include "journal/model/record.h"
#include "session/model/equipment.h"
#include "session/model/session.h"
#include "shared/model/error.h"

namespace session {

// The records' data (protocol/README.md). Id, times, approx and hidden are the envelope's: decode takes them from the
// record; encode leaves them to whoever builds the record. decode_*: protocol_invalid for another kind, or a required
// field missing or wrong.
std::string encode_session_data(const Session& session);
shared::Result<Session> decode_session(const journal::Record& record);

std::string encode_set_data(const LoggedSet& set);
shared::Result<LoggedSet> decode_set(const journal::Record& record);

std::string encode_rest_change_data(const RestChange& change);
shared::Result<RestChange> decode_rest_change(const journal::Record& record);  // set_id, session_id, add_ms required

std::string encode_weight_plate_data(const WeightPlate& plate);
shared::Result<WeightPlate> decode_weight_plate(const journal::Record& record);

std::string encode_handle_data(const Handle& handle);
shared::Result<Handle> decode_handle(const journal::Record& record);

}  // namespace session
