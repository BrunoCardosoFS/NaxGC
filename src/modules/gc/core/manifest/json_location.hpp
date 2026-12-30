/*
NaxTV
Copyright (C) 2026 Bruno Cardoso <brunocardosofs@gmail.com>

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License along
with this program. If not, see <https://www.gnu.org/licenses/>
*/

#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "common/util/result.hpp"

namespace naxtv::gc {

struct JsonSourceLocation {
	int line{1};
	int column{1};
};

/**
 * Converts a 0-based byte offset inside `text` to 1-based line and column coordinates.
 * Handles LF, CRLF, CR, and UTF-8 multi-byte sequences.
 */
JsonSourceLocation byte_offset_to_location(std::string_view text, std::size_t byte_offset) noexcept;

/**
 * Maps JSON paths (matching manifest_parser/manifest_validator diagnostic paths)
 * to 1-based line and column locations in the source JSON text.
 */
class JsonLocationIndex {
public:
	static JsonLocationIndex build(std::string_view json_text);

	std::optional<JsonSourceLocation> find(std::string_view json_path, bool prefer_duplicate = false) const;

	bool empty() const noexcept { return locations_.empty(); }

private:
	std::unordered_map<std::string, JsonSourceLocation> locations_;
	std::unordered_map<std::string, JsonSourceLocation> duplicate_locations_;
};

/**
 * Populates `line` and `column` on any Diagnostic whose `json_path` resolves in `index`.
 */
void attach_diagnostic_locations(std::vector<Diagnostic> &diagnostics, const JsonLocationIndex &index);

} // namespace naxtv::gc
