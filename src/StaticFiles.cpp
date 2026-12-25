#include "StaticFiles.h"

#include <fstream>
#include <iterator>
#include <system_error>

namespace fs = std::filesystem;

namespace
{
    std::string contentType(const fs::path& file)
    {
        static const std::map<std::string, std::string> types = {
            {".html", "text/html; charset=utf-8"},
            {".css", "text/css; charset=utf-8"},
            {".js", "text/javascript; charset=utf-8"},
            {".svg", "image/svg+xml"},
            {".woff2", "font/woff2"}};
        const auto it = types.find(file.extension().string());
        return it == types.end() ? "" : it->second;
    }
}

StaticFiles::StaticFiles(const fs::path& folder)
{
    std::error_code error;
    for (fs::recursive_directory_iterator it(folder, error), end; !error && it != end; it.increment(error))
    {
        if (it->is_regular_file() && !contentType(it->path()).empty())
        {
            files_[fs::relative(it->path(), folder).generic_string()] = it->path();
        }
    }
}

crow::response StaticFiles::get(const std::string& name) const
{
    const auto it = files_.find(name);
    if (it == files_.end()) return crow::response(404, "Not found");

    std::ifstream file(it->second, std::ios::binary);
    if (!file) return crow::response(404, "Not found");

    crow::response response(std::string(std::istreambuf_iterator<char>(file), {}));
    response.set_header("Content-Type", contentType(it->second));
    response.set_header("Cache-Control", "no-cache");
    response.set_header("X-Content-Type-Options", "nosniff");
    response.set_header("Referrer-Policy", "no-referrer");
    // The page may only load its own files. Even if an answer contained a script, it could not run.
    response.set_header("Content-Security-Policy",
                        "default-src 'none'; script-src 'self'; style-src 'self'; font-src 'self'; "
                        "img-src 'self' data:; connect-src 'self' ws://localhost:* ws://127.0.0.1:*; "
                        "base-uri 'none'; form-action 'none'; frame-ancestors 'none'");
    return response;
}

fs::path findFrontend(const fs::path& program)
{
    std::error_code error;
    const fs::path here = fs::current_path(error);
    const fs::path beside = fs::absolute(program, error).parent_path();

    for (const fs::path& base : {here, here.parent_path(), beside, beside.parent_path()})
    {
        if (fs::exists(base / "Frontend" / "index.html", error)) return base / "Frontend";
    }
    return {};
}
