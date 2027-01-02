#pragma once

#include <string>
#include <vector>

namespace subbot::xyzbot {

std::vector<std::string> listMacros();
bool importNamed(std::string const& name, std::string* error = nullptr);
bool importFile(std::string const& path, std::string* error = nullptr);
bool exportNamed(std::string const& name, std::string* savedName = nullptr,
                 std::string* error = nullptr);

} // namespace subbot::xyzbot
