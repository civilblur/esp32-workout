#pragma once

#include <cstdint>
#include <string>
#include <string_view>

#include "journal/model/record.h"
#include "shared/model/error.h"

namespace journal {

// CRC-32 (IEEE, as zlib.crc32).
uint32_t crc32(std::string_view bytes);

// The record envelope as one JSON object (`seq` left out when 0). `data` is written as it is.
std::string encode_record_json(const Record& record);

// The journal's line on flash: encode_record_json, a space, the CRC-32 of the JSON bytes as 8 lower-case hex
// characters, "\n".
std::string encode_record_line(const Record& record);

// A line without its "\n". protocol_invalid on a bad CRC or a bad envelope (decode_record_json).
shared::Result<Record> decode_record_line(std::string_view line);

// One envelope without the CRC (seed records, fixtures, pulled records). protocol_invalid on bad JSON, a bad id or
// writer, a bad or missing value. An unknown kind is not an error: it decodes as `other`.
shared::Result<Record> decode_record_json(std::string_view text);

}  // namespace journal
