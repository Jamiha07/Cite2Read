// server_main.cpp
// The web version of Cite2Read.
//
//   1. Loads the papers and builds the word index (a few seconds).
//   2. Starts a small web server on YOUR computer only (127.0.0.1), so nobody else can reach it.
//   3. Open  http://localhost:8080  in your browser to search.
//
// The server only answers GET requests. The real work is done by WebApi (the data structures).
// The page itself is web/index.html; it is read from disk on every visit, so you can edit it and refresh.
//
// Usage:   cite2read_server [path/to/papers.tsv] [port]

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#endif

#ifdef _MSC_VER
#pragma warning(push, 0)   // the web library is not ours: do not show its warnings
#endif
#include "httplib.h"
#ifdef _MSC_VER
#pragma warning(pop)
#endif

#include <chrono>
#include <cstddef>
#include <exception>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

#include "inverted_index.h"
#include "loader.h"
#include "search_engine.h"
#include "web_api.h"

// CMake gives us the real folders (see CMakeLists.txt).
#ifndef DATA_DIR
#define DATA_DIR "data"
#endif
#ifndef WEB_DIR
#define WEB_DIR "web"
#endif

namespace {

// Reads a number from the address (like limit=20). Anything unreadable gives `fallback`.
std::size_t numberParam(const httplib::Request& request, const char* name, std::size_t fallback) {
    if (!request.has_param(name)) {
        return fallback;
    }
    try {
        const long long value = std::stoll(request.get_param_value(name));
        return value < 0 ? fallback : static_cast<std::size_t>(value);
    } catch (const std::exception&) {
        return fallback;
    }
}

void sendJson(httplib::Response& response, const std::string& json, int status = 200) {
    response.status = status;
    response.set_header("Cache-Control", "no-store");
    response.set_content(json, "application/json; charset=utf-8");
}

bool readWholeFile(const std::string& path, std::string& text) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        return false;
    }
    std::ostringstream buffer;
    buffer << file.rdbuf();
    text = buffer.str();
    return true;
}

}  // namespace

int main(int argc, char** argv) {
    const std::string dataPath = (argc > 1) ? argv[1] : std::string(DATA_DIR) + "/papers.tsv";
    int port = 8080;
    if (argc > 2) {
        try {
            port = std::stoi(argv[2]);
        } catch (const std::exception&) {
            std::cerr << "The port must be a number, like 8080.\n";
            return 1;
        }
    }

    try {
        std::cout << "Loading papers from " << dataPath << " ...\n";
        const LoadResult loaded = loadPapers(dataPath);
        if (loaded.papers.empty()) {
            std::cerr << "No papers found in " << dataPath << "\n";
            return 1;
        }
        std::cout << "Building the word index for " << loaded.papers.size() << " papers ...\n";
        InvertedIndex index;
        index.build(loaded.papers);
        const SearchEngine engine(loaded.papers, index);
        const WebApi api(loaded.papers, index, engine);

        httplib::Server server;

        // The page. We serve exactly one file, so nobody can ask for other files on your computer.
        server.Get("/", [](const httplib::Request&, httplib::Response& response) {
            std::string html;
            if (!readWholeFile(std::string(WEB_DIR) + "/index.html", html)) {
                response.status = 404;
                response.set_content("web/index.html was not found. Check that the web folder is next to src.",
                                     "text/plain; charset=utf-8");
                return;
            }
            response.set_header("Cache-Control", "no-store");
            response.set_content(html, "text/html; charset=utf-8");
        });

        server.Get("/api/search", [&](const httplib::Request& request, httplib::Response& response) {
            try {
                sendJson(response, api.search(request.get_param_value("q"), request.get_param_value("domain"),
                                              request.get_param_value("sort"), numberParam(request, "limit", 20),
                                              request.get_param_value("all") == "1",
                                              static_cast<int>(numberParam(request, "from", 0)),
                                              static_cast<int>(numberParam(request, "to", 0))));
            } catch (const std::exception& error) {
                sendJson(response, "{\"error\":\"The search failed.\"}", 500);
                std::cerr << "Search error: " << error.what() << "\n";
            }
        });

        server.Get("/api/paper", [&](const httplib::Request& request, httplib::Response& response) {
            const std::string json = api.paper(request.get_param_value("id"));
            if (json.empty()) {
                sendJson(response, "{\"error\":\"There is no paper with that id.\"}", 404);
            } else {
                sendJson(response, json);
            }
        });

        server.Get("/api/reading", [&](const httplib::Request& request, httplib::Response& response) {
            try {
                sendJson(response, api.reading(request.get_param_value("q"), request.get_param_value("domain"),
                                               request.get_param_value("all") == "1",
                                               static_cast<int>(numberParam(request, "from", 0)),
                                               static_cast<int>(numberParam(request, "to", 0))));
            } catch (const std::exception& error) {
                sendJson(response, "{\"error\":\"The reading order failed.\"}", 500);
                std::cerr << "Reading order error: " << error.what() << "\n";
            }
        });

        server.Get("/api/topics", [&](const httplib::Request&, httplib::Response& response) {
            sendJson(response, api.topics());
        });

        server.Get("/api/suggest", [&](const httplib::Request& request, httplib::Response& response) {
            sendJson(response, api.suggest(request.get_param_value("prefix")));
        });

        server.Get("/api/authors", [&](const httplib::Request& request, httplib::Response& response) {
            sendJson(response, api.authors(request.get_param_value("q")));
        });

        server.Get("/api/connect", [&](const httplib::Request& request, httplib::Response& response) {
            const std::string json = api.connect(request.get_param_value("from"), request.get_param_value("to"));
            if (json.empty()) {
                sendJson(response, "{\"error\":\"Unknown author.\"}", 404);
            } else {
                sendJson(response, json);
            }
        });

        server.Get("/api/links", [&](const httplib::Request& request, httplib::Response& response) {
            const std::string json = api.links(request.get_param_value("id"));
            if (json.empty()) {
                sendJson(response, "{\"error\":\"There is no paper with that id.\"}", 404);
            } else {
                sendJson(response, json);
            }
        });

        server.Get("/api/info", [&](const httplib::Request&, httplib::Response& response) {
            sendJson(response, api.info());
        });

        std::cout << "\nCite2Read is ready. Open this address in your browser:\n"
                  << "    http://localhost:" << port << "\n\n"
                  << "Close this window (or press Ctrl+C) to stop it.\n";

        if (!server.listen("127.0.0.1", port)) {
            std::cerr << "\nCould not start on port " << port << ". Another program may be using it.\n"
                      << "Try another port, for example:  cite2read_server " << dataPath << " 8081\n";
            return 1;
        }
    } catch (const std::exception& error) {
        std::cerr << "Error: " << error.what() << "\n";
        return 1;
    }
    return 0;
}
