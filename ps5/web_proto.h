#pragma once
// Platform-independent HTTP header validation & runtime status serialization
// for ViceHUD Native Web Settings UI (shared by PS5 runtime and Desktop CTest suite).

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <string>

#include "gfx_html.h"

namespace vicehud_web {

static constexpr size_t kMaxHttpHeaderBytes = 8192u;
static constexpr size_t kMaxHttpBodyBytes   = 8192u;

struct RuntimeStatus {
    std::string build = "waiting";
    std::string mapbase = "0x400000";
    bool aslr = false;
    std::string vhi_tag;
    std::string active_lang = "zh-Hans";
    bool lang_ini_loaded = false;
    bool supports_dialogue_backdrop = true;
    bool card_installed = false;
    std::string card_warning;

    static std::string esc(const std::string& s, size_t max_bytes = 64) {
        std::string clipped = vicehud_html::truncate_utf8(s, max_bytes);
        std::string out;
        out.reserve(clipped.size() + 4);
        for (char c : clipped) {
            if (static_cast<unsigned char>(c) < 0x20u) continue;
            if (c == '"' || c == '\\') out.push_back('\\');
            out.push_back(c);
        }
        return out;
    }

    std::string to_json() const {
        std::string out;
        out.reserve(384);
        out += "{\"version\":\"v0.13.0\",\"build\":\"";
        out += esc(build, 32);
        out += "\",\"mapbase\":\"";
        out += esc(mapbase, 32);
        out += "\",\"aslr\":";
        out += aslr ? "true" : "false";
        out += ",\"vhi_tag\":\"";
        out += esc(vhi_tag, 64);
        out += "\",\"active_lang\":\"";
        out += esc(active_lang, 24);
        out += "\",\"lang_ini\":";
        out += lang_ini_loaded ? "true" : "false";
        out += ",\"supports_dialogue_backdrop\":";
        out += supports_dialogue_backdrop ? "true" : "false";
        out += ",\"card_installed\":";
        out += card_installed ? "true" : "false";
        out += ",\"card_warning\":\"";
        out += esc(card_warning, 128);
        out += "\"}";
        return out;
    }
};

struct ParsedHttpHeaders {
    bool ok = false;
    bool has_content_length = false;
    bool has_transfer_encoding = false;
    size_t content_length = 0;
};

// Scans ALL HTTP header lines (past the request line), rejecting duplicate Content-Length
// headers, invalid numeric values, or Transfer-Encoding (unsupported).
inline ParsedHttpHeaders parse_http_headers(const std::string& headers) {
    ParsedHttpHeaders res{};
    size_t pos = headers.find("\r\n");
    if (pos == std::string::npos) {
        res.ok = true;
        return res;
    }
    pos += 2;
    while (pos < headers.size()) {
        size_t eol = headers.find("\r\n", pos);
        std::string line = (eol == std::string::npos) ? headers.substr(pos) : headers.substr(pos, eol - pos);
        if (!line.empty()) {
            size_t colon = line.find(':');
            if (colon == std::string::npos) return res;
            std::string name = line.substr(0, colon);
            while (!name.empty() && std::isspace(static_cast<unsigned char>(name.back()))) name.pop_back();
            for (char& ch : name) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));

            std::string val = line.substr(colon + 1);
            size_t a = 0, b = val.size();
            while (a < b && std::isspace(static_cast<unsigned char>(val[a]))) ++a;
            while (b > a && std::isspace(static_cast<unsigned char>(val[b - 1]))) --b;
            val = val.substr(a, b - a);

            if (name == "transfer-encoding") {
                res.has_transfer_encoding = true;
            } else if (name == "content-length") {
                if (val.empty()) return res;
                size_t parsed = 0;
                for (char ch : val) {
                    if (ch < '0' || ch > '9') return res;
                    if (parsed > 10000000u) return res;
                    parsed = parsed * 10u + static_cast<size_t>(ch - '0');
                }
                if (res.has_content_length) {
                    // Reject duplicate Content-Length headers to eliminate smuggling/ambiguity
                    return res;
                }
                res.has_content_length = true;
                res.content_length = parsed;
            }
        }
        if (eol == std::string::npos) break;
        pos = eol + 2;
    }
    res.ok = true;
    return res;
}

} // namespace vicehud_web
