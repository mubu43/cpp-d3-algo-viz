// main.cpp
// -----------------------------------------------------------------------------
// Crow-based HTTP + WebSocket server. Two routes:
//   GET /            -> serves the static frontend (index.html and assets)
//   WS  /ws          -> control + step-event channel
//
// Wire protocol (JSON, text frames):
//   Client -> Server:
//     {"cmd":"start","algorithm":"bubble_sort","params":{...}}
//     {"cmd":"pause"}
//     {"cmd":"resume"}
//     {"cmd":"step","n":1}
//     {"cmd":"speed","value":2.0}
//     {"cmd":"stop"}
//     {"cmd":"list"}                  -> server responds with available algos
//   Server -> Client:
//     A stream of StepEvent JSON objects: {"type":"...","seq":N,"ts":...,
//                                          "payload":{...}}
//     Plus ack/info frames: {"type":"ack","payload":{...}}
//                           {"type":"error","payload":{...}}
// -----------------------------------------------------------------------------
#include <crow.h>

#include <filesystem>
#include <fstream>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <unordered_map>

#include <nlohmann/json.hpp>

#include "core/AlgorithmRegistry.hpp"
#include "server/Session.hpp"

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace {

// Serve a small set of static files from a directory (the frontend build
// output). For a production deployment you'd front this with nginx, but for
// a self-contained demo Crow does fine.
std::string mime_for(const std::string& path) {
    if (path.ends_with(".html")) return "text/html; charset=utf-8";
    if (path.ends_with(".js"))   return "application/javascript; charset=utf-8";
    if (path.ends_with(".css"))  return "text/css; charset=utf-8";
    if (path.ends_with(".json")) return "application/json; charset=utf-8";
    if (path.ends_with(".svg"))  return "image/svg+xml";
    return "application/octet-stream";
}

crow::response serve_file(const fs::path& root, const std::string& rel) {
    fs::path resolved = fs::weakly_canonical(root / rel);
    // Path traversal guard: refuse anything that escapes the root.
    auto root_canon = fs::weakly_canonical(root);
    auto mismatch = std::mismatch(root_canon.begin(), root_canon.end(),
                                   resolved.begin(), resolved.end());
    if (mismatch.first != root_canon.end()) {
        return crow::response(403);
    }
    if (!fs::exists(resolved) || !fs::is_regular_file(resolved)) {
        return crow::response(404);
    }
    std::ifstream in(resolved, std::ios::binary);
    std::ostringstream ss;
    ss << in.rdbuf();
    crow::response r(ss.str());
    r.add_header("Content-Type", mime_for(resolved.string()));
    return r;
}

}  // namespace

int main(int argc, char** argv) {
    int port = 8080;
    fs::path frontend_root = "frontend";
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--port" && i + 1 < argc) port = std::stoi(argv[++i]);
        else if (a == "--frontend" && i + 1 < argc) frontend_root = argv[++i];
    }

    crow::SimpleApp app;

    // --- Static files -------------------------------------------------------
    CROW_ROUTE(app, "/")([&]() {
        return serve_file(frontend_root, "index.html");
    });
    CROW_ROUTE(app, "/<path>")
    ([&](const std::string& path) { return serve_file(frontend_root, path); });
    CROW_ROUTE(app, "/js/<path>")
    ([&](const std::string& path) {
        return serve_file(frontend_root, "js/" + path);
    });
    CROW_ROUTE(app, "/js/visualizers/<path>")
    ([&](const std::string& path) {
        return serve_file(frontend_root, "js/visualizers/" + path);
    });

    // --- WebSocket ----------------------------------------------------------
    // We keep one Session per active connection.
    std::mutex sessions_mu;
    std::unordered_map<crow::websocket::connection*,
                       std::shared_ptr<algoviz::Session>>
        sessions;

    CROW_WEBSOCKET_ROUTE(app, "/ws")
        .onopen([&](crow::websocket::connection& conn) {
            CROW_LOG_INFO << "ws open: " << &conn;
            auto sess = std::make_shared<algoviz::Session>(
                [&conn](const std::string& msg) {
                    // Crow's send_text is thread-safe wrt the io_context.
                    conn.send_text(msg);
                });
            std::lock_guard<std::mutex> lk(sessions_mu);
            sessions[&conn] = std::move(sess);
        })
        .onclose([&](crow::websocket::connection& conn,
                     const std::string& reason, std::uint16_t code) {
            (void)reason; (void)code;
            CROW_LOG_INFO << "ws close: " << &conn;
            std::shared_ptr<algoviz::Session> sess;
            {
                std::lock_guard<std::mutex> lk(sessions_mu);
                auto it = sessions.find(&conn);
                if (it != sessions.end()) {
                    sess = it->second;
                    sessions.erase(it);
                }
            }
            // Destructor cancels + joins the worker.
            sess.reset();
        })
        .onmessage([&](crow::websocket::connection& conn,
                       const std::string& data, bool is_binary) {
            if (is_binary) return;  // unused
            std::shared_ptr<algoviz::Session> sess;
            {
                std::lock_guard<std::mutex> lk(sessions_mu);
                auto it = sessions.find(&conn);
                if (it == sessions.end()) return;
                sess = it->second;
            }
            json msg;
            try {
                msg = json::parse(data);
            } catch (std::exception& e) {
                conn.send_text(
                    json{{"type", "error"},
                         {"payload", {{"what", "bad_json"}, {"detail", e.what()}}}}
                        .dump());
                return;
            }
            const std::string cmd = msg.value("cmd", "");
            try {
                if (cmd == "start") {
                    sess->start(msg.at("algorithm").get<std::string>(),
                                msg.value("params", json::object()));
                    conn.send_text(json{{"type", "ack"},
                                        {"payload", {{"cmd", "start"}}}}
                                       .dump());
                } else if (cmd == "pause") {
                    sess->pause();
                } else if (cmd == "resume") {
                    sess->resume();
                } else if (cmd == "step") {
                    sess->step(msg.value("n", 1));
                } else if (cmd == "speed") {
                    sess->set_speed(msg.value("value", 1.0));
                } else if (cmd == "stop") {
                    sess->stop();
                } else if (cmd == "list") {
                    conn.send_text(
                        json{{"type", "list"},
                             {"payload",
                              {{"algorithms",
                                algoviz::AlgorithmRegistry::instance().list()}}}}
                            .dump());
                } else {
                    conn.send_text(
                        json{{"type", "error"},
                             {"payload",
                              {{"what", "unknown_cmd"}, {"cmd", cmd}}}}
                            .dump());
                }
            } catch (std::exception& e) {
                conn.send_text(
                    json{{"type", "error"},
                         {"payload", {{"what", e.what()}}}}
                        .dump());
            }
        });

    CROW_LOG_INFO << "Algorithm Visualizer listening on http://localhost:"
                  << port;
    app.port(port).multithreaded().run();
    return 0;
}
