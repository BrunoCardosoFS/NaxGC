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

#include "modules/gc/core/manifest/json_location.hpp"

#include <algorithm>
#include <cstdint>
#include <utility>

namespace naxtv::gc {

namespace {

constexpr int kMaxJsonLocationDepth = 256;

bool is_json_whitespace(char c) noexcept
{
	return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

bool is_utf8_lead_byte(unsigned char b) noexcept
{
	return (b & 0xC0u) != 0x80u;
}

void append_utf8(uint32_t cp, std::string &out)
{
	if (cp <= 0x7Fu) {
		out.push_back(static_cast<char>(cp));
	} else if (cp <= 0x7FFu) {
		out.push_back(static_cast<char>(0xC0u | (cp >> 6)));
		out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
	} else if (cp <= 0xFFFFu) {
		out.push_back(static_cast<char>(0xE0u | (cp >> 12)));
		out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
		out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
	} else if (cp <= 0x10FFFFu) {
		out.push_back(static_cast<char>(0xF0u | (cp >> 18)));
		out.push_back(static_cast<char>(0x80u | ((cp >> 12) & 0x3Fu)));
		out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
		out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
	}
}

bool parse_hex4(std::string_view text, std::size_t pos, uint32_t &out) noexcept
{
	if (pos + 4 > text.size()) {
		return false;
	}
	uint32_t val = 0;
	for (std::size_t i = 0; i < 4; ++i) {
		const char c = text[pos + i];
		val <<= 4;
		if (c >= '0' && c <= '9') {
			val |= static_cast<uint32_t>(c - '0');
		} else if (c >= 'a' && c <= 'f') {
			val |= static_cast<uint32_t>(c - 'a' + 10);
		} else if (c >= 'A' && c <= 'F') {
			val |= static_cast<uint32_t>(c - 'A' + 10);
		} else {
			return false;
		}
	}
	out = val;
	return true;
}

class JsonScanner {
public:
	explicit JsonScanner(std::string_view text, std::unordered_map<std::string, JsonSourceLocation> &locations,
			     std::unordered_map<std::string, JsonSourceLocation> &duplicates)
		: text_(text),
		  locations_(locations),
		  duplicates_(duplicates)
	{
	}

	void scan()
	{
		skip_whitespace();
		if (eof()) {
			return;
		}
		record_location("", current_location());
		parse_value("", 0);
	}

private:
	std::string_view text_;
	std::size_t pos_{0};
	int line_{1};
	int col_{1};
	std::unordered_map<std::string, JsonSourceLocation> &locations_;
	std::unordered_map<std::string, JsonSourceLocation> &duplicates_;

	bool eof() const noexcept { return pos_ >= text_.size(); }
	char peek() const noexcept { return text_[pos_]; }
	JsonSourceLocation current_location() const noexcept { return JsonSourceLocation{line_, col_}; }

	void advance_char() noexcept
	{
		if (eof()) {
			return;
		}
		const char c = text_[pos_];
		if (c == '\r') {
			++pos_;
			if (!eof() && text_[pos_] == '\n') {
				++pos_;
			}
			++line_;
			col_ = 1;
		} else if (c == '\n') {
			++pos_;
			++line_;
			col_ = 1;
		} else {
			++pos_;
			if (is_utf8_lead_byte(static_cast<unsigned char>(c))) {
				++col_;
			}
		}
	}

	void skip_whitespace() noexcept
	{
		while (!eof() && is_json_whitespace(peek())) {
			advance_char();
		}
	}

	void record_location(const std::string &path, JsonSourceLocation loc)
	{
		auto [it, inserted] = locations_.emplace(path, loc);
		if (!inserted) {
			duplicates_.emplace(path, loc);
		}
	}

	bool parse_string(std::string *out_unescaped)
	{
		if (eof() || peek() != '"') {
			return false;
		}
		advance_char(); // opening '"'

		while (!eof()) {
			const char c = peek();
			if (c == '"') {
				advance_char();
				return true;
			}
			if (c == '\\') {
				advance_char();
				if (eof()) {
					return false;
				}
				const char esc = peek();
				if (esc == 'u') {
					advance_char();
					uint32_t code = 0;
					if (!parse_hex4(text_, pos_, code)) {
						return false;
					}
					for (int k = 0; k < 4; ++k) {
						advance_char();
					}
					if (code >= 0xD800u && code <= 0xDBFFu && pos_ + 6 <= text_.size() &&
					    text_[pos_] == '\\' && text_[pos_ + 1] == 'u') {
						uint32_t low = 0;
						if (parse_hex4(text_, pos_ + 2, low) && low >= 0xDC00u &&
						    low <= 0xDFFFu) {
							for (int k = 0; k < 6; ++k) {
								advance_char();
							}
							code = 0x10000u + (((code - 0xD800u) << 10) | (low - 0xDC00u));
						}
					}
					if (out_unescaped != nullptr) {
						append_utf8(code, *out_unescaped);
					}
				} else {
					if (out_unescaped != nullptr) {
						switch (esc) {
						case '"':
							out_unescaped->push_back('"');
							break;
						case '\\':
							out_unescaped->push_back('\\');
							break;
						case '/':
							out_unescaped->push_back('/');
							break;
						case 'b':
							out_unescaped->push_back('\b');
							break;
						case 'f':
							out_unescaped->push_back('\f');
							break;
						case 'n':
							out_unescaped->push_back('\n');
							break;
						case 'r':
							out_unescaped->push_back('\r');
							break;
						case 't':
							out_unescaped->push_back('\t');
							break;
						default:
							out_unescaped->push_back(esc);
							break;
						}
					}
					advance_char();
				}
			} else {
				if (out_unescaped != nullptr) {
					out_unescaped->push_back(c);
				}
				advance_char();
			}
		}
		return false;
	}

	bool parse_value(const std::string &path, int depth)
	{
		if (depth > kMaxJsonLocationDepth) {
			return false;
		}
		skip_whitespace();
		if (eof()) {
			return false;
		}

		const char c = peek();
		if (c == '{') {
			return parse_object(path, depth + 1);
		}
		if (c == '[') {
			return parse_array(path, depth + 1);
		}
		if (c == '"') {
			return parse_string(nullptr);
		}
		if (c == '-' || (c >= '0' && c <= '9')) {
			while (!eof()) {
				const char nc = peek();
				if ((nc >= '0' && nc <= '9') || nc == '-' || nc == '+' || nc == '.' || nc == 'e' ||
				    nc == 'E') {
					advance_char();
				} else {
					break;
				}
			}
			return true;
		}
		if (c == 't' || c == 'f' || c == 'n') {
			while (!eof()) {
				const char lc = peek();
				if (lc >= 'a' && lc <= 'z') {
					advance_char();
				} else {
					break;
				}
			}
			return true;
		}
		return false;
	}

	bool parse_object(const std::string &path, int depth)
	{
		advance_char(); // '{'
		skip_whitespace();
		if (!eof() && peek() == '}') {
			advance_char();
			return true;
		}

		std::string key;
		std::string child_path;
		while (!eof()) {
			skip_whitespace();
			if (eof() || peek() != '"') {
				return false;
			}
			const JsonSourceLocation key_loc = current_location();
			key.clear();
			if (!parse_string(&key)) {
				return false;
			}

			child_path.clear();
			if (path.empty()) {
				child_path = key;
			} else {
				child_path.reserve(path.size() + 1 + key.size());
				child_path.append(path);
				child_path.push_back('.');
				child_path.append(key);
			}
			record_location(child_path, key_loc);

			skip_whitespace();
			if (eof() || peek() != ':') {
				return false;
			}
			advance_char(); // ':'

			if (!parse_value(child_path, depth)) {
				return false;
			}

			skip_whitespace();
			if (eof()) {
				return false;
			}
			if (peek() == ',') {
				advance_char();
				continue;
			}
			if (peek() == '}') {
				advance_char();
				return true;
			}
			return false;
		}
		return false;
	}

	bool parse_array(const std::string &path, int depth)
	{
		advance_char(); // '['
		skip_whitespace();
		if (!eof() && peek() == ']') {
			advance_char();
			return true;
		}

		std::size_t index = 0;
		std::string elem_path;
		while (!eof()) {
			skip_whitespace();
			if (eof()) {
				return false;
			}
			const JsonSourceLocation elem_loc = current_location();
			elem_path = path + "[" + std::to_string(index) + "]";
			record_location(elem_path, elem_loc);

			if (!parse_value(elem_path, depth)) {
				return false;
			}
			++index;

			skip_whitespace();
			if (eof()) {
				return false;
			}
			if (peek() == ',') {
				advance_char();
				continue;
			}
			if (peek() == ']') {
				advance_char();
				return true;
			}
			return false;
		}
		return false;
	}
};

} // namespace

JsonSourceLocation byte_offset_to_location(std::string_view text, std::size_t byte_offset) noexcept
{
	JsonSourceLocation loc{1, 1};
	const std::size_t limit = std::min(byte_offset, text.size());
	for (std::size_t i = 0; i < limit; ++i) {
		const char c = text[i];
		if (c == '\r') {
			++loc.line;
			loc.column = 1;
			if (i + 1 < limit && text[i + 1] == '\n') {
				++i;
			}
		} else if (c == '\n') {
			++loc.line;
			loc.column = 1;
		} else {
			if (is_utf8_lead_byte(static_cast<unsigned char>(c))) {
				++loc.column;
			}
		}
	}
	return loc;
}

JsonLocationIndex JsonLocationIndex::build(std::string_view json_text)
{
	JsonLocationIndex index;
	JsonScanner scanner(json_text, index.locations_, index.duplicate_locations_);
	scanner.scan();
	return index;
}

std::optional<JsonSourceLocation> JsonLocationIndex::find(std::string_view json_path, bool prefer_duplicate) const
{
	const std::string key(json_path);
	if (prefer_duplicate) {
		auto dup_it = duplicate_locations_.find(key);
		if (dup_it != duplicate_locations_.end()) {
			return dup_it->second;
		}
	}

	auto exact_it = locations_.find(key);
	if (exact_it != locations_.end()) {
		return exact_it->second;
	}

	std::string cur = key;
	while (!cur.empty()) {
		if (cur.back() == ']') {
			const std::size_t open = cur.rfind('[');
			if (open == std::string::npos) {
				break;
			}
			cur.erase(open);
		} else {
			const std::size_t dot = cur.rfind('.');
			const std::size_t bracket = cur.rfind('[');
			if (dot == std::string::npos && bracket == std::string::npos) {
				cur.clear();
			} else if (bracket != std::string::npos && (dot == std::string::npos || bracket > dot)) {
				cur.erase(bracket);
			} else {
				cur.erase(dot);
			}
		}

		if (!cur.empty()) {
			auto parent_it = locations_.find(cur);
			if (parent_it != locations_.end()) {
				return parent_it->second;
			}
		}
	}

	auto root_it = locations_.find("");
	if (root_it != locations_.end()) {
		return root_it->second;
	}
	return std::nullopt;
}

void attach_diagnostic_locations(std::vector<Diagnostic> &diagnostics, const JsonLocationIndex &index)
{
	if (index.empty()) {
		return;
	}
	for (Diagnostic &d : diagnostics) {
		if (d.line.has_value() || d.json_path.empty()) {
			continue;
		}
		const bool prefer_dup = (d.code == "NXG-E011");
		const std::optional<JsonSourceLocation> loc = index.find(d.json_path, prefer_dup);
		if (loc.has_value()) {
			d.line = loc->line;
			d.column = loc->column;
		}
	}
}

} // namespace naxtv::gc
