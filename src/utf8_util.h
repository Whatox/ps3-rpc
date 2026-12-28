#pragma once
#include <string>

namespace utf8 {

std::string wide_to_utf8(const std::wstring& wstr);
std::wstring utf8_to_wide(const std::string& str);
std::string json_escape(const std::string& s);
std::string trim(const std::string& s);
std::string strip_html_tags(const std::string& html);
std::string decode_html_entities(const std::string& s);
std::string to_upper_ascii(std::string s);

}
