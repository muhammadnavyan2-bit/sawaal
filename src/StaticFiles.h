#pragma once

#include <filesystem>
#include <map>
#include <string>

#include "crow/http_response.h"

// Serves the files of the chat page.
//
// The list of files is made once, at the start. A request can only ever match a
// name on that list, so nobody can ask for "../../some/private/file".
class StaticFiles
{
public:
    explicit StaticFiles(const std::filesystem::path& folder);

    bool empty() const { return files_.empty(); }
    crow::response get(const std::string& name) const;

private:
    std::map<std::string, std::filesystem::path> files_;
};

// Looks for the Frontend folder next to the current folder and next to the program.
std::filesystem::path findFrontend(const std::filesystem::path& program);
