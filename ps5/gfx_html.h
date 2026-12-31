#pragma once
// Budget-aware Scaleform GFx HTML formatting helpers for ViceHUD Native.
// Strictly guarantees every rendered HTML payload fits within VH_HTML_CAP - 1 (447 B)
// without ever splitting UTF-8 codepoints, HTML entities, or closing </font></p> tags.

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace vicehud_html {

inline std::string truncate_utf8(const std::string& s, size_t max_bytes) {
    if (s.size() <= max_bytes) return s;
    size_t n = max_bytes;
    while (n > 0 && (static_cast<uint8_t>(s[n]) & 0xc0u) == 0x80u) --n;
    return s.substr(0, n);
}

inline std::string html_escape(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 16);
    for (char c : s) {
        if (c == '&') out += "&amp;";
        else if (c == '<') out += "&lt;";
        else if (c == '>') out += "&gt;";
        else if (c == '\r' || c == '\n') out.push_back(' ');
        else out.push_back(c);
    }
    return out;
}

inline size_t escaped_byte_len(char c) {
    if (c == '&') return 5;
    if (c == '<' || c == '>') return 4;
    return 1;
}

// Truncates raw UTF-8 text at codepoint boundaries so that html_escape(result).size() <= max_escaped_bytes.
// Optionally appends "..." when truncated and space allows (>= 6 bytes).
inline std::string fit_escaped_utf8(const std::string& raw, size_t max_escaped_bytes,
                                    std::string* out_raw_kept = nullptr,
                                    bool ellipsis_on_trunc = true) {
    if (max_escaped_bytes == 0 || raw.empty()) {
        if (out_raw_kept) out_raw_kept->clear();
        return {};
    }
    size_t total_esc = 0;
    for (char c : raw) total_esc += escaped_byte_len(c);
    if (total_esc <= max_escaped_bytes) {
        if (out_raw_kept) *out_raw_kept = raw;
        return html_escape(raw);
    }

    const bool use_dots = ellipsis_on_trunc && max_escaped_bytes >= 6;
    const size_t limit = use_dots ? (max_escaped_bytes - 3) : max_escaped_bytes;

    size_t pos = 0;
    size_t used_esc = 0;
    size_t last_ok_pos = 0;
    while (pos < raw.size()) {
        uint8_t lead = static_cast<uint8_t>(raw[pos]);
        size_t cp_len = 1;
        if ((lead & 0x80u) == 0x00u) cp_len = 1;
        else if ((lead & 0xE0u) == 0xC0u) cp_len = 2;
        else if ((lead & 0xF0u) == 0xE0u) cp_len = 3;
        else if ((lead & 0xF8u) == 0xF0u) cp_len = 4;
        if (pos + cp_len > raw.size()) break;

        size_t cp_esc = 0;
        for (size_t k = 0; k < cp_len; ++k) cp_esc += escaped_byte_len(raw[pos + k]);
        if (used_esc + cp_esc > limit) break;
        used_esc += cp_esc;
        pos += cp_len;
        last_ok_pos = pos;
    }

    std::string kept = raw.substr(0, last_ok_pos);
    while (!kept.empty() && kept.back() == ' ') kept.pop_back();
    if (use_dots && !kept.empty()) kept += "...";
    if (out_raw_kept) *out_raw_kept = kept;
    return html_escape(kept);
}

// Escape multi-line text (converting '\n' to "<br/>") within max_escaped_bytes.
inline std::string fit_escaped_multiline(const std::string& raw, size_t max_escaped_bytes,
                                         std::string* out_raw_kept = nullptr) {
    if (max_escaped_bytes == 0 || raw.empty()) {
        if (out_raw_kept) out_raw_kept->clear();
        return {};
    }
    std::string out;
    std::string kept;
    size_t pos = 0;
    size_t used = 0;
    while (pos < raw.size()) {
        if (raw[pos] == '\n') {
            if (used + 5 > max_escaped_bytes) break;
            out += "<br/>";
            kept.push_back('\n');
            used += 5;
            ++pos;
            continue;
        }
        if (raw[pos] == '\r') {
            ++pos;
            continue;
        }
        uint8_t lead = static_cast<uint8_t>(raw[pos]);
        size_t cp_len = 1;
        if ((lead & 0x80u) == 0x00u) cp_len = 1;
        else if ((lead & 0xE0u) == 0xC0u) cp_len = 2;
        else if ((lead & 0xF0u) == 0xE0u) cp_len = 3;
        else if ((lead & 0xF8u) == 0xF0u) cp_len = 4;
        if (pos + cp_len > raw.size()) break;

        size_t cp_esc = 0;
        for (size_t k = 0; k < cp_len; ++k) cp_esc += escaped_byte_len(raw[pos + k]);
        if (used + cp_esc > max_escaped_bytes) break;
        for (size_t k = 0; k < cp_len; ++k) {
            char c = raw[pos + k];
            if (c == '&') out += "&amp;";
            else if (c == '<') out += "&lt;";
            else if (c == '>') out += "&gt;";
            else out.push_back(c);
            kept.push_back(c);
        }
        used += cp_esc;
        pos += cp_len;
    }
    if (out_raw_kept) *out_raw_kept = kept;
    return out;
}

inline size_t measure_escaped_multiline(const std::string& raw) {
    size_t used = 0;
    for (char c : raw) {
        if (c == '\n') used += 5;
        else if (c == '\r') continue;
        else used += escaped_byte_len(c);
    }
    return used;
}

// Active game Scaleform font script family (GTA VI loads only one locale's font_lib at runtime).
enum class ScriptLocale : uint8_t {
    Chinese  = 0, // zh-Hans / zh-Hant: Hanzi + CJK punct + Latin/ASCII (no Japanese kana / Hangul / Cyrillic)
    Japanese = 1, // ja: Hanzi + Hiragana/Katakana + CJK punct + Latin/ASCII
    Korean   = 2, // ko: Hangul + CJK punct + Latin/ASCII
    Cyrillic = 3, // ru / uk / be: Cyrillic + Latin/ASCII
    Latin    = 4, // en / pt-BR / es / de / fr / etc.: ASCII + Latin-1/Extended
};

inline ScriptLocale resolve_script_locale_code(const std::string& code) noexcept {
    if (code.empty()) return ScriptLocale::Chinese;
    auto starts_ci = [&](const char* pref) {
        size_t i = 0;
        while (pref[i] != '\0') {
            if (i >= code.size()) return false;
            unsigned char a = static_cast<unsigned char>(code[i]);
            unsigned char b = static_cast<unsigned char>(pref[i]);
            if (a >= 'A' && a <= 'Z') a = static_cast<unsigned char>(a - 'A' + 'a');
            if (a != b) return false;
            ++i;
        }
        return (i == code.size() || code[i] == '-' || code[i] == '_');
    };
    if (starts_ci("zh")) return ScriptLocale::Chinese;
    if (starts_ci("ja") || starts_ci("jp")) return ScriptLocale::Japanese;
    if (starts_ci("ko") || starts_ci("kr")) return ScriptLocale::Korean;
    if (starts_ci("ru") || starts_ci("uk") || starts_ci("be")) return ScriptLocale::Cyrillic;
    return ScriptLocale::Latin;
}

// Determines the active GTA VI game font script family from the loaded .vhi tag and optional lang.ini code.
// Crucially, if a player runs Chinese GTA VI (.vhi tagged zh-Hans/zh-Hant or untagged) with ui_lang=en,
// the game font is STILL Chinese unless an explicit non-Chinese .vhi tag or custom lang.ini code overrides it.
inline ScriptLocale resolve_game_script_locale(const std::string& vhi_tag,
                                               const std::string& active_lang_code,
                                               bool custom_lang_loaded) noexcept {
    if (custom_lang_loaded && !active_lang_code.empty()) {
        return resolve_script_locale_code(active_lang_code);
    }
    if (vhi_tag.empty()) return ScriptLocale::Chinese;
    const size_t colon = vhi_tag.rfind(':');
    if (colon == std::string::npos || colon + 1 >= vhi_tag.size()) {
        return ScriptLocale::Chinese; // Base Veyra-2026.12.7 tag is zh-Hans
    }
    return resolve_script_locale_code(vhi_tag.substr(colon + 1));
}

inline bool is_scaleform_safe_text(const std::string& s,
                                   ScriptLocale locale = ScriptLocale::Chinese) {
    if (s.empty()) return false;
    for (size_t i = 0; i < s.size();) {
        uint8_t c = static_cast<uint8_t>(s[i]);
        if (c < 0x80u) {
            ++i;
            continue;
        }
        uint32_t cp = 0;
        size_t n = 0;
        if ((c & 0xe0u) == 0xc0u && i + 1 < s.size() &&
            (static_cast<uint8_t>(s[i + 1]) & 0xc0u) == 0x80u) {
            cp = ((c & 0x1fu) << 6) | (static_cast<uint8_t>(s[i + 1]) & 0x3fu);
            if (cp < 0x80u) return false;
            n = 2;
        } else if ((c & 0xf0u) == 0xe0u && i + 2 < s.size() &&
                   (static_cast<uint8_t>(s[i + 1]) & 0xc0u) == 0x80u &&
                   (static_cast<uint8_t>(s[i + 2]) & 0xc0u) == 0x80u) {
            cp = ((c & 0x0fu) << 12) | ((static_cast<uint8_t>(s[i + 1]) & 0x3fu) << 6) |
                 (static_cast<uint8_t>(s[i + 2]) & 0x3fu);
            if (cp < 0x800u || (cp >= 0xd800u && cp <= 0xdfffu)) return false;
            n = 3;
        } else {
            return false; // Reject malformed UTF-8 and 4-byte supplementary/emoji codepoints
        }

        const bool latin_common = (cp <= 0x024fu) || (cp >= 0x2000u && cp <= 0x206fu);
        const bool cjk_punct    = (cp >= 0x3000u && cp <= 0x303fu);
        const bool fullwidth_p  = (cp >= 0xff00u && cp <= 0xff65u) || (cp >= 0xffe0u && cp <= 0xffefu);
        const bool hanzi        = (cp >= 0x4e00u && cp <= 0x9fffu) || (cp >= 0xf900u && cp <= 0xfaffu);
        const bool kana         = (cp >= 0x3040u && cp <= 0x30ffu) ||
                                  (cp >= 0x31f0u && cp <= 0x31ffu) ||
                                  (cp >= 0xff66u && cp <= 0xff9fu);
        const bool hangul       = (cp >= 0x1100u && cp <= 0x11ffu) ||
                                  (cp >= 0x3130u && cp <= 0x318fu) ||
                                  (cp >= 0xac00u && cp <= 0xd7afu);
        const bool cyrillic     = (cp >= 0x0400u && cp <= 0x04ffu);

        bool ok = false;
        switch (locale) {
            case ScriptLocale::Chinese:
                // Excludes Japanese kana (Issue #6), Hangul, Bopomofo, Cyrillic, Arabic, etc.
                ok = latin_common || cjk_punct || hanzi || fullwidth_p;
                break;
            case ScriptLocale::Japanese:
                ok = latin_common || cjk_punct || hanzi || kana || fullwidth_p;
                break;
            case ScriptLocale::Korean:
                ok = latin_common || cjk_punct || hangul || fullwidth_p;
                break;
            case ScriptLocale::Cyrillic:
                ok = latin_common || cyrillic;
                break;
            case ScriptLocale::Latin:
                ok = latin_common;
                break;
        }
        if (!ok) return false;
        i += n;
    }
    return true;
}

// Validates native in-game strings (e.g. radio station names read directly from GTA VI's active text_store).
// Allows all Unicode BMP scripts (Latin, CJK, Hangul, Cyrillic, Greek, etc.) since the active game font owns them,
// while rejecting malformed UTF-8, control chars (<0x20), and 4-byte emoji/supplementary plane codepoints.
inline bool is_valid_native_bmp_text(const std::string& s) {
    if (s.empty()) return false;
    for (size_t i = 0; i < s.size();) {
        uint8_t c = static_cast<uint8_t>(s[i]);
        if (c < 0x20u) return false;
        if (c < 0x80u) {
            ++i;
            continue;
        }
        if ((c & 0xe0u) == 0xc0u && i + 1 < s.size() && (static_cast<uint8_t>(s[i + 1]) & 0xc0u) == 0x80u) {
            i += 2;
            continue;
        }
        if ((c & 0xf0u) == 0xe0u && i + 2 < s.size() &&
            (static_cast<uint8_t>(s[i + 1]) & 0xc0u) == 0x80u &&
            (static_cast<uint8_t>(s[i + 2]) & 0xc0u) == 0x80u) {
            i += 3;
            continue;
        }
        return false; // Reject invalid UTF-8 or 4-byte supplementary/emoji
    }
    return true;
}

struct RenderedParts {
    std::string html;
    std::string kept_text;
    std::string kept_en;
};

// Shared two-line budget allocator that recycles unused space in both directions.
inline void allocate_bilingual_pair(const std::string& primary,
                                    const std::string& secondary,
                                    size_t text_budget,
                                    size_t min_secondary,
                                    size_t primary_pct,
                                    std::string& out_esc_p,
                                    std::string& out_esc_s,
                                    std::string* kept_p = nullptr,
                                    std::string* kept_s = nullptr) {
    const std::string full_p = html_escape(primary);
    const std::string full_s = html_escape(secondary);
    if (full_p.size() + full_s.size() <= text_budget) {
        out_esc_p = full_p;
        out_esc_s = full_s;
        if (kept_p) *kept_p = primary;
        if (kept_s) *kept_s = secondary;
        return;
    }
    if (full_p.size() + min_secondary <= text_budget) {
        out_esc_p = full_p;
        if (kept_p) *kept_p = primary;
        out_esc_s = fit_escaped_utf8(secondary, text_budget - out_esc_p.size(), kept_s, true);
        return;
    }
    if (full_s.size() + 48 <= text_budget) {
        out_esc_s = full_s;
        if (kept_s) *kept_s = secondary;
        out_esc_p = fit_escaped_utf8(primary, text_budget - out_esc_s.size(), kept_p, true);
        return;
    }
    size_t p_cap = std::max<size_t>(48, (text_budget * primary_pct) / 100);
    if (p_cap + min_secondary <= text_budget) {
        out_esc_p = fit_escaped_utf8(primary, p_cap, kept_p, true);
        size_t s_budget = (text_budget > out_esc_p.size()) ? (text_budget - out_esc_p.size()) : 0;
        if (s_budget >= min_secondary) {
            out_esc_s = fit_escaped_utf8(secondary, s_budget, kept_s, true);
            return;
        }
    }
    out_esc_p = fit_escaped_utf8(primary, text_budget, kept_p, true);
    out_esc_s.clear();
    if (kept_s) kept_s->clear();
}

// Shared budget allocator for "<prefix_tag><text><optional_en></p>" templates.
// Guarantees html.size() <= max_bytes with intact HTML tags & closing </font></p>.
inline RenderedParts build_tagged_bilingual_html(const char* align,
                                                 const std::string& tag,
                                                 const std::string& tag_hex,
                                                 int text_sz,
                                                 const char* text_color,
                                                 const std::string& text,
                                                 int en_sz,
                                                 const char* en_color,
                                                 const std::string& en,
                                                 bool want_bilingual,
                                                 size_t max_bytes = 447,
                                                 ScriptLocale locale = ScriptLocale::Chinese) {
    RenderedParts res{};
    const std::string open_p = std::string("<p align=\"") + align + "\">";
    const std::string close_p = "</p>";
    const std::string text_open = "<font face=\"$font0\" size=\"" + std::to_string(text_sz) +
                                  "\" color=\"" + text_color + "\">";
    const std::string text_close = "</font>";
    const std::string en_open = "<br/><font face=\"$font0\" size=\"" + std::to_string(en_sz) +
                                "\" color=\"" + en_color + "\">";
    const std::string en_close = "</font>";

    std::string tag_open, tag_close;
    std::string esc_tag;
    if (!tag.empty()) {
        tag_open = "<font face=\"$font1\" size=\"" + std::to_string(text_sz) +
                   "\" color=\"" + tag_hex + "\"><b>";
        tag_close = ": </b></font>";
        esc_tag = fit_escaped_utf8(tag, 36, nullptr, false);
    }

    size_t base_overhead = open_p.size() + close_p.size() +
                           (esc_tag.empty() ? 0 : (tag_open.size() + esc_tag.size() + tag_close.size())) +
                           text_open.size() + text_close.size();
    if (base_overhead >= max_bytes) {
        esc_tag.clear();
        base_overhead = open_p.size() + close_p.size() + text_open.size() + text_close.size();
        if (base_overhead >= max_bytes) return res;
    }

    const size_t avail = max_bytes - base_overhead;
    const bool allow_en = want_bilingual && !en.empty() && en != text && is_scaleform_safe_text(en, locale);
    const size_t en_overhead = en_open.size() + en_close.size();

    std::string esc_text;
    std::string esc_en;
    if (allow_en && avail > en_overhead + 16) {
        allocate_bilingual_pair(text, en, avail - en_overhead, 24, 58,
                                esc_text, esc_en, &res.kept_text, &res.kept_en);
        if (esc_en.empty()) {
            esc_text = fit_escaped_utf8(text, avail, &res.kept_text, true);
        }
    } else {
        esc_text = fit_escaped_utf8(text, avail, &res.kept_text, true);
    }

    res.html.reserve(max_bytes);
    res.html += open_p;
    if (!esc_tag.empty()) {
        res.html += tag_open;
        res.html += esc_tag;
        res.html += tag_close;
    }
    res.html += text_open;
    res.html += esc_text;
    res.html += text_close;
    if (!esc_en.empty()) {
        res.html += en_open;
        res.html += esc_en;
        res.html += en_close;
    }
    res.html += close_p;
    return res;
}

inline RenderedParts build_npc_head_html(const std::string& wrapped_text,
                                         const std::string& wrapped_en,
                                         int sz,
                                         int en_sz,
                                         bool want_bilingual,
                                         size_t max_bytes = 447,
                                         ScriptLocale locale = ScriptLocale::Chinese,
                                         const char* accent_dot_hex = nullptr,
                                         bool ascii_safe = false) {
    RenderedParts res{};
    const std::string open_p = "<p align=\"center\">";
    const std::string close_p = "</p>";
    std::string dot_prefix;
    if (accent_dot_hex && accent_dot_hex[0]) {
        // Pure-ASCII vertical accent bar avoids U+25CF ("●") which renders as "VI" in GTA VI's Chinese $font1!
        dot_prefix = std::string("<font face=\"$font1\" size=\"") + std::to_string(sz) +
                     "\" color=\"" + accent_dot_hex + "\"><b>| </b></font>";
        (void)ascii_safe;
    }
    const std::string text_open = "<font face=\"$font0\" size=\"" + std::to_string(sz) + "\" color=\"#FFFFFF\">";
    const std::string text_close = "</font>";
    const std::string en_open = "<br/><font face=\"$font0\" size=\"" + std::to_string(en_sz) + "\" color=\"#CBD5E1\">";
    const std::string en_close = "</font>";

    const size_t base_overhead = open_p.size() + close_p.size() + dot_prefix.size() + text_open.size() + text_close.size();
    if (base_overhead >= max_bytes) return res;
    const size_t avail = max_bytes - base_overhead;
    const size_t en_overhead = en_open.size() + en_close.size();
    const bool allow_en = want_bilingual && !wrapped_en.empty() && wrapped_en != wrapped_text &&
                          is_scaleform_safe_text(wrapped_en, locale);

    std::string esc_text;
    std::string esc_en;
    if (allow_en && avail > en_overhead + 16) {
        const size_t text_budget = avail - en_overhead;
        const size_t full_p_len = measure_escaped_multiline(wrapped_text);
        const size_t full_e_len = measure_escaped_multiline(wrapped_en);
        if (full_p_len + full_e_len <= text_budget) {
            esc_text = fit_escaped_multiline(wrapped_text, full_p_len, &res.kept_text);
            esc_en = fit_escaped_multiline(wrapped_en, full_e_len, &res.kept_en);
        } else if (full_p_len + 20 <= text_budget) {
            esc_text = fit_escaped_multiline(wrapped_text, full_p_len, &res.kept_text);
            esc_en = fit_escaped_multiline(wrapped_en, text_budget - esc_text.size(), &res.kept_en);
        } else if (full_e_len + 48 <= text_budget) {
            esc_en = fit_escaped_multiline(wrapped_en, full_e_len, &res.kept_en);
            esc_text = fit_escaped_multiline(wrapped_text, text_budget - esc_en.size(), &res.kept_text);
        } else {
            size_t primary_cap = std::max<size_t>(48, (text_budget * 58) / 100);
            esc_text = fit_escaped_multiline(wrapped_text, primary_cap, &res.kept_text);
            size_t en_budget = (text_budget > esc_text.size()) ? (text_budget - esc_text.size()) : 0;
            if (en_budget >= 20) {
                esc_en = fit_escaped_multiline(wrapped_en, en_budget, &res.kept_en);
            } else {
                esc_text = fit_escaped_multiline(wrapped_text, avail, &res.kept_text);
            }
        }
    } else {
        esc_text = fit_escaped_multiline(wrapped_text, avail, &res.kept_text);
    }

    res.html.reserve(max_bytes);
    res.html += open_p + dot_prefix + text_open + esc_text + text_close;
    if (!esc_en.empty()) {
        res.html += en_open + esc_en + en_close;
    }
    res.html += close_p;
    return res;
}

inline std::string build_lyric_html(const std::string& zh, const std::string& en,
                                    int zh_sz, int en_sz, bool bold,
                                    const char* zh_col, const char* en_col,
                                    size_t max_bytes = 447,
                                    ScriptLocale locale = ScriptLocale::Chinese) {
    if (zh.empty() && en.empty()) return {};
    const std::string open_p = "<p align=\"right\">";
    const std::string close_p = "</p>";
    if (!zh.empty()) {
        const std::string z_open = std::string("<font face=\"") + (bold ? "$font1" : "$font0") + "\" size=\"" +
                                   std::to_string(zh_sz) + "\" color=\"" + zh_col + "\">" + (bold ? "<b>" : "");
        const std::string z_close = std::string(bold ? "</b>" : "") + "</font>";
        const std::string e_open = "<br/><font face=\"$font0\" size=\"" + std::to_string(en_sz) +
                                   "\" color=\"" + en_col + "\">";
        const std::string e_close = "</font>";
        size_t base_ov = open_p.size() + close_p.size() + z_open.size() + z_close.size();
        if (base_ov >= max_bytes) return {};
        size_t avail = max_bytes - base_ov;
        bool show_en = !en.empty() && en != zh && is_scaleform_safe_text(en, locale);
        size_t e_ov = e_open.size() + e_close.size();

        std::string esc_zh, esc_en;
        if (show_en && avail > e_ov + 16) {
            allocate_bilingual_pair(zh, en, avail - e_ov, 20, 56, esc_zh, esc_en);
            if (esc_en.empty()) esc_zh = fit_escaped_utf8(zh, avail, nullptr, true);
        } else {
            esc_zh = fit_escaped_utf8(zh, avail, nullptr, true);
        }
        std::string out = open_p + z_open + esc_zh + z_close;
        if (!esc_en.empty()) out += e_open + esc_en + e_close;
        out += close_p;
        return out;
    }
    if (is_scaleform_safe_text(en, locale)) {
        const std::string e_open = "<font face=\"$font0\" size=\"" + std::to_string(std::max(12, zh_sz - 2)) +
                                   "\" color=\"" + zh_col + "\">";
        const std::string e_close = "</font>";
        size_t base_ov = open_p.size() + close_p.size() + e_open.size() + e_close.size();
        if (base_ov >= max_bytes) return {};
        return open_p + e_open + fit_escaped_utf8(en, max_bytes - base_ov, nullptr, true) + e_close + close_p;
    }
    return {};
}

inline std::string build_song_banner_html(const std::string& title,
                                          const std::string& artist,
                                          const std::string& station,
                                          int t_sz, int s_sz,
                                          size_t max_bytes = 447) {
    if (title.empty() && artist.empty() && station.empty()) return {};
    const std::string open_p = "<p align=\"right\">";
    const std::string close_p = "</p>";
    const std::string t_open = "<font face=\"$font1\" size=\"" + std::to_string(t_sz) + "\" color=\"#FFFFFF\"><b>";
    const std::string t_close = "</b></font>";
    const std::string s_open = std::string(title.empty() ? "" : "<br/>") +
                               "<font face=\"$font0\" size=\"" + std::to_string(s_sz) + "\" color=\"#CBD5E1\">";
    const std::string s_close = "</font>";
    const std::string dot_sep = "  <font color=\"#38BDF8\">·</font>  ";
    const std::string st_open = "<font color=\"#38BDF8\">";
    const std::string st_close = "</font>";

    size_t fixed = open_p.size() + close_p.size();
    if (!title.empty()) fixed += t_open.size() + t_close.size();
    bool has_sub = (!artist.empty() || !station.empty());
    if (has_sub) fixed += s_open.size() + s_close.size();
    if (!station.empty()) fixed += st_open.size() + st_close.size();
    if (!artist.empty() && !station.empty()) fixed += dot_sep.size();
    if (fixed >= max_bytes) return {};

    size_t rem = max_bytes - fixed;
    std::string esc_t, esc_a, esc_st;
    if (!title.empty()) {
        size_t reserve_sub = has_sub ? std::min<size_t>(rem / 2, 72) : 0;
        size_t t_cap = (rem > reserve_sub) ? (rem - reserve_sub) : rem;
        esc_t = fit_escaped_utf8(title, std::min<size_t>(t_cap, 96), nullptr, true);
        rem -= esc_t.size();
    }
    if (!artist.empty() && !station.empty()) {
        size_t st_cap = std::min<size_t>(48, rem / 2);
        esc_st = fit_escaped_utf8(station, st_cap, nullptr, true);
        rem -= esc_st.size();
        esc_a = fit_escaped_utf8(artist, rem, nullptr, true);
    } else if (!artist.empty()) {
        esc_a = fit_escaped_utf8(artist, rem, nullptr, true);
    } else if (!station.empty()) {
        esc_st = fit_escaped_utf8(station, rem, nullptr, true);
    }

    std::string out = open_p;
    if (!esc_t.empty()) out += t_open + esc_t + t_close;
    if (!esc_a.empty() || !esc_st.empty()) {
        out += s_open;
        if (!esc_a.empty()) out += esc_a;
        if (!esc_st.empty()) {
            if (!esc_a.empty()) out += dot_sep;
            out += st_open + esc_st + st_close;
        }
        out += s_close;
    }
    out += close_p;
    return out;
}

inline std::string build_tactical_pill_html(const std::string& tag_hex, int pill_sz,
                                            const std::string& title, const std::string& detail,
                                            size_t max_bytes = 447) {
    const std::string p1 = "<p align=\"left\"><font face=\"$font1\" size=\"" + std::to_string(pill_sz) +
                           "\" color=\"" + tag_hex + "\"><b>";
    const std::string p2 = "</b></font><font face=\"$font0\" size=\"" + std::to_string(pill_sz) +
                           "\" color=\"#E5E7EB\">  ·  ";
    const std::string p3 = "</font></p>";
    const size_t fixed = p1.size() + p2.size() + p3.size();
    if (fixed >= max_bytes) return {};
    size_t rem = max_bytes - fixed;
    std::string esc_t = fit_escaped_utf8(title, std::min<size_t>(48, rem / 3), nullptr, true);
    rem -= esc_t.size();
    std::string esc_d = fit_escaped_utf8(detail, rem, nullptr, true);
    return p1 + esc_t + p2 + esc_d + p3;
}

// Safely replaces the first literal "%d" in fmt with value (never calls printf on external strings).
inline std::string replace_first_int_placeholder(const std::string& fmt, int value) {
    std::string out = fmt;
    const size_t pos = out.find("%d");
    if (pos != std::string::npos) {
        out.replace(pos, 2, std::to_string(value));
    }
    return out;
}

// Semantic tone for menu feedback/context lines (R4 Section 6: white=read, cyan=focus, green=ok, yellow=warn, red=err)
enum class MenuTone : uint8_t {
    Info = 0,
    Success = 1,
    Warning = 2,
    Error = 3,
};

// Budget-guaranteed Native 4K Level-1 Menu Header HTML (slot 10) — strictly <= max_bytes with intact closing tags.
inline std::string build_menu_header_html(const char* version_str,
                                          const std::string& title_sub,
                                          int row_1based, int total_rows,
                                          int items_above, int items_below,
                                          int active_tab,
                                          const std::string tab_names[4],
                                          size_t max_bytes = 447,
                                          bool ascii_safe = false,
                                          int title_sz = 34,
                                          int sub_sz = 24,
                                          int tab_sz = 26) {
    const std::string sep_dot = ascii_safe ? " - " : "  ·  ";
    const std::string p_open = std::string("<p align=\"left\"><font face=\"$font1\" size=\"") + std::to_string(title_sz) +
                               "\" color=\"#56E1D4\"><b>ViceHUD Native " + version_str +
                               "</b></font><font face=\"$font0\" size=\"" + std::to_string(sub_sz) + "\" color=\"#BDCADA\">" + sep_dot;
    std::string counter = " (" + std::to_string(row_1based) + "/" + std::to_string(total_rows) + ")";
    if (items_above > 0) counter += (ascii_safe ? " ^" : " ↑") + std::to_string(items_above);
    if (items_below > 0) counter += (ascii_safe ? " v" : " ↓") + std::to_string(items_below);
    const std::string mid = "</font><br/><font face=\"$font0\" size=\"" + std::to_string(tab_sz) + "\" color=\"#8FA3B8\">";
    const std::string sel_open = "<font face=\"$font1\" size=\"" + std::to_string(tab_sz) + "\" color=\"#56E1D4\"><b>[";
    const std::string sel_close = "]</b></font>";
    const std::string sep = "   ";
    const std::string p_close = "</font></p>";

    const size_t fixed = p_open.size() + counter.size() + mid.size() +
                         sel_open.size() + sel_close.size() + 3 * sep.size() + p_close.size();
    if (fixed >= max_bytes) return {};

    size_t rem = max_bytes - fixed;
    size_t sub_cap = std::min<size_t>(36, (rem * 28) / 100);
    std::string esc_sub = fit_escaped_utf8(title_sub, sub_cap, nullptr, true);
    rem -= esc_sub.size();

    // Water-filling allocation across the 4 tabs so short tabs donate unused bytes to longer tabs
    std::array<std::string, 4> esc_tabs{};
    std::array<size_t, 4> full_lens{};
    for (int t = 0; t < 4; ++t) full_lens[t] = html_escape(tab_names[t]).size();
    std::array<bool, 4> done{false, false, false, false};
    size_t tabs_rem = rem;
    for (int pass = 0; pass < 4; ++pass) {
        int left = 0;
        for (int t = 0; t < 4; ++t) if (!done[t]) ++left;
        if (left == 0) break;
        size_t share = tabs_rem / static_cast<size_t>(left);
        bool progressed = false;
        for (int t = 0; t < 4; ++t) {
            if (!done[t] && full_lens[t] <= share) {
                esc_tabs[t] = html_escape(tab_names[t]);
                tabs_rem -= esc_tabs[t].size();
                done[t] = true;
                progressed = true;
            }
        }
        if (!progressed) {
            for (int t = 0; t < 4; ++t) {
                if (!done[t]) {
                    size_t cap = tabs_rem / static_cast<size_t>(left);
                    esc_tabs[t] = fit_escaped_utf8(tab_names[t], cap, nullptr, true);
                    tabs_rem -= esc_tabs[t].size();
                    done[t] = true;
                    --left;
                }
            }
            break;
        }
    }

    std::string hdr = p_open + esc_sub + counter + mid;
    for (int t = 0; t < 4; ++t) {
        if (t > 0) hdr += sep;
        if (t == active_tab) hdr += sel_open + esc_tabs[t] + sel_close;
        else hdr += esc_tabs[t];
    }
    hdr += p_close;
    return hdr;
}

inline std::string build_menu_header_html(const char* version_str,
                                          const std::string& title_sub,
                                          int row_1based, int total_rows,
                                          int items_above, int items_below,
                                          int active_tab,
                                          const char* const tab_names[4],
                                          size_t max_bytes = 447,
                                          bool ascii_safe = false,
                                          int title_sz = 34,
                                          int sub_sz = 24,
                                          int tab_sz = 26) {
    std::string arr[4] = {
        tab_names[0] ? tab_names[0] : "",
        tab_names[1] ? tab_names[1] : "",
        tab_names[2] ? tab_names[2] : "",
        tab_names[3] ? tab_names[3] : "",
    };
    return build_menu_header_html(version_str, title_sub, row_1based, total_rows,
                                  items_above, items_below, active_tab, arr, max_bytes, ascii_safe,
                                  title_sz, sub_sz, tab_sz);
}

// Budget-guaranteed Native 4K Level-2 Submenu Header HTML (reuses slot 10; R4 Section 4).
// Completely hides all 4 Level-1 tabs and repeated brand/version text; renders clean breadcrumb + live summary.
inline std::string build_menu_submenu_header_html(const std::string& parent_tab,
                                                  const std::string& page_title,
                                                  const std::string& status_summary,
                                                  int row_1based, int total_rows,
                                                  int items_above, int items_below,
                                                  size_t max_bytes = 447,
                                                  bool ascii_safe = false,
                                                  int title_sz = 34,
                                                  int sub_sz = 24) {
    const std::string back_sym = ascii_safe ? "&lt; " : "‹ ";
    const int parent_sz = std::max(20, title_sz - 6);
    const int summary_sz = std::max(18, sub_sz - 1);
    const std::string p_open = "<p align=\"left\"><font face=\"$font1\" size=\"" + std::to_string(title_sz) + "\" color=\"#56E1D4\"><b>" + back_sym +
                               "</b></font><font face=\"$font0\" size=\"" + std::to_string(parent_sz) + "\" color=\"#BDCADA\">";
    const std::string slash = " / </font><font face=\"$font1\" size=\"" + std::to_string(title_sz) + "\" color=\"#F3F7FA\"><b>";
    std::string counter = "   " + std::to_string(row_1based) + "/" + std::to_string(total_rows);
    if (items_above > 0) counter += (ascii_safe ? " ^" : " ↑") + std::to_string(items_above);
    if (items_below > 0) counter += (ascii_safe ? " v" : " ↓") + std::to_string(items_below);
    const std::string cnt_open = "</b></font><font face=\"$font0\" size=\"" + std::to_string(sub_sz) + "\" color=\"#56E1D4\">" + counter;
    const std::string sub_open = "</font><br/><font face=\"$font0\" size=\"" + std::to_string(summary_sz) + "\" color=\"#BDCADA\">";
    const std::string p_close  = "</font></p>";

    const size_t fixed = p_open.size() + slash.size() + cnt_open.size() + sub_open.size() + p_close.size();
    if (fixed >= max_bytes) return {};

    size_t rem = max_bytes - fixed;
    size_t parent_cap = std::min<size_t>(48, (rem * 24) / 100);
    std::string esc_parent = fit_escaped_utf8(parent_tab, parent_cap, nullptr, true);
    rem -= esc_parent.size();

    size_t title_cap = std::min<size_t>(96, (rem * 48) / 100);
    std::string esc_title = fit_escaped_utf8(page_title, title_cap, nullptr, true);
    rem -= esc_title.size();

    std::string esc_status = fit_escaped_utf8(status_summary, rem, nullptr, true);
    return p_open + esc_parent + slash + esc_title + cnt_open + sub_open + esc_status + p_close;
}

struct MenuRowInput {
    std::string label;
    std::string value;
    bool selected = false;
    bool is_submenu = false;
    bool disabled = false;
    bool ascii_safe = false;
    bool is_bool_on = false;
    bool is_bool_off = false;
    bool is_action = false;
    bool action_armed = false;
};

// Budget-guaranteed Native 4K Menu Row Block HTML (1-2 rows + optional dimmed peek row) — strictly <= max_bytes.
// Keeps uniform font size across selected/unselected rows so cursor movement never causes layout jitter (R4 Section 6.1).
inline std::string build_menu_row_block_html(const MenuRowInput* rows, int count,
                                             int sel_sz, int nrm_sz,
                                             bool has_peek,
                                             const std::string& peek_label,
                                             const std::string& peek_value,
                                             const std::string& more_text,
                                             size_t max_bytes = 447) {
    if (count <= 0) return {};
    if (count > 2) count = 2;

    // Set size on the outer $font0 wrapper AND place a single ASCII space inside the blank line separator
    // so Scaleform GFx never falls back to defaultTextFormat (12 pt) for the inter-row gap between Row 0 and Row 1!
    // Guarantees measured_h == 3 * L(nrm_sz) across Compact (30pt), Standard (36pt) and Large (48pt).
    const std::string open_wrap = "<p align=\"left\"><font face=\"$font0\" size=\"" + std::to_string(nrm_sz) + "\">";
    const std::string close_wrap = "</font></p>";
    const std::string row_sep = "<br/> <br/>";

    struct RowTags {
        std::string l_open, l_close, v_open, v_close;
    };
    RowTags rt[2]{};
    size_t rows_fixed = open_wrap.size() + close_wrap.size();
    for (int k = 0; k < count; ++k) {
        if (k > 0) rows_fixed += row_sep.size();
        const std::string marker = rows[k].ascii_safe ? "&gt; " : "› ";
        if (rows[k].selected) {
            rt[k].l_open  = "<font face=\"$font1\" size=\"" + std::to_string(sel_sz) + "\" color=\"#56E1D4\"><b>" +
                            marker + "</b></font><font face=\"$font1\" size=\"" + std::to_string(sel_sz) + "\" color=\"#F3F7FA\"><b>";
            rt[k].l_close = "</b></font>    ";
            if (rows[k].disabled) {
                rt[k].v_open  = "<font face=\"$font1\" size=\"" + std::to_string(sel_sz) + "\" color=\"#FF7D89\">";
                rt[k].v_close = "</font>";
            } else if (rows[k].action_armed) {
                rt[k].v_open  = "<font face=\"$font1\" size=\"" + std::to_string(sel_sz) + "\" color=\"#FFD28A\"><b>";
                rt[k].v_close = "</b></font>";
            } else if (rows[k].is_submenu || rows[k].is_action) {
                rt[k].v_open  = "<font face=\"$font1\" size=\"" + std::to_string(sel_sz) + "\" color=\"#78FFF0\"><b>";
                rt[k].v_close = "</b></font>";
            } else if (rows[k].is_bool_on) {
                // Clean emerald green with NO circle/dot prefix (U+25CF renders as "VI" & U+25CB as tofu box in GTA VI $font0/$font1)
                rt[k].v_open  = "<font face=\"$font1\" size=\"" + std::to_string(sel_sz) + "\" color=\"#65DBA2\"><b>";
                rt[k].v_close = "</b></font>";
            } else if (rows[k].is_bool_off) {
                rt[k].v_open  = "<font face=\"$font1\" size=\"" + std::to_string(sel_sz) + "\" color=\"#BDCADA\"><b>";
                rt[k].v_close = "</b></font>";
            } else {
                rt[k].v_open  = "<font face=\"$font1\" size=\"" + std::to_string(sel_sz) + "\" color=\"#78FFF0\"><b>&lt; ";
                rt[k].v_close = " &gt;</b></font>";
            }
        } else {
            rt[k].l_open  = "<font size=\"" + std::to_string(nrm_sz) + "\" color=\"" +
                            (rows[k].disabled ? "#8FA3B8" : "#F3F7FA") + "\">   ";
            rt[k].l_close = "</font>    ";
            if (rows[k].disabled) {
                rt[k].v_open  = "<font size=\"" + std::to_string(nrm_sz) + "\" color=\"#8FA3B8\">";
                rt[k].v_close = "</font>";
            } else if (rows[k].is_bool_on) {
                rt[k].v_open  = "<font size=\"" + std::to_string(nrm_sz) + "\" color=\"#65DBA2\">";
                rt[k].v_close = "</font>";
            } else if (rows[k].is_bool_off) {
                rt[k].v_open  = "<font size=\"" + std::to_string(nrm_sz) + "\" color=\"#8FA3B8\">";
                rt[k].v_close = "</font>";
            } else {
                rt[k].v_open  = "<font size=\"" + std::to_string(nrm_sz) + "\" color=\"#BDCADA\">";
                rt[k].v_close = "</font>";
            }
        }
        rows_fixed += rt[k].l_open.size() + rt[k].l_close.size() + rt[k].v_open.size() + rt[k].v_close.size();
    }
    if (rows_fixed >= max_bytes) return {};

    // Peek line fixed tags (scales proportionally with menu size preset)
    const int pk_sz = std::max(20, nrm_sz - 8);
    const std::string pk_open = "<br/> <br/><font size=\"" + std::to_string(pk_sz) + "\" color=\"#6B7E94\">   ";
    const std::string pk_sep  = "   ";
    const std::string pk_close = "</font>";
    const size_t peek_min_bytes = pk_open.size() + pk_close.size() + 10;

    size_t total_avail = max_bytes - rows_fixed;
    size_t row_text_budget = total_avail;
    if (has_peek && total_avail > peek_min_bytes + 48) {
        size_t peek_reserve = std::min<size_t>(total_avail - 48, pk_open.size() + pk_close.size() + 42);
        row_text_budget = total_avail - peek_reserve;
    }

    // Water-filling across the 2*count row text slots (label/value) so short values lend bytes to longer labels!
    const int nslots = count * 2;
    std::array<std::string, 4> raw_slots{};
    std::array<std::string, 4> esc_slots{};
    std::array<size_t, 4> full_lens{};
    std::array<bool, 4> done{false, false, false, false};
    for (int k = 0; k < count; ++k) {
        raw_slots[k * 2]     = rows[k].label;
        raw_slots[k * 2 + 1] = rows[k].value;
    }
    for (int i = 0; i < nslots; ++i) full_lens[i] = html_escape(raw_slots[i]).size();

    size_t rem_rows = row_text_budget;
    for (int pass = 0; pass < nslots; ++pass) {
        int left = 0;
        for (int i = 0; i < nslots; ++i) if (!done[i]) ++left;
        if (left == 0) break;
        size_t share = rem_rows / static_cast<size_t>(left);
        bool progressed = false;
        for (int i = 0; i < nslots; ++i) {
            if (!done[i] && full_lens[i] <= share) {
                esc_slots[i] = html_escape(raw_slots[i]);
                rem_rows -= esc_slots[i].size();
                done[i] = true;
                progressed = true;
            }
        }
        if (!progressed) {
            for (int i = 0; i < nslots; ++i) {
                if (!done[i]) {
                    size_t cap = rem_rows / static_cast<size_t>(left);
                    esc_slots[i] = fit_escaped_utf8(raw_slots[i], cap, nullptr, true);
                    rem_rows -= esc_slots[i].size();
                    done[i] = true;
                    --left;
                }
            }
            break;
        }
    }

    std::string body = open_wrap;
    for (int k = 0; k < count; ++k) {
        if (k > 0) body += row_sep;
        body += rt[k].l_open + esc_slots[k * 2] + rt[k].l_close +
                rt[k].v_open + esc_slots[k * 2 + 1] + rt[k].v_close;
    }

    // Dynamically fit dimmed peek row into the EXACT remaining bytes (or omit cleanly if space is exhausted)
    if (has_peek && body.size() + close_wrap.size() + pk_open.size() + pk_close.size() < max_bytes) {
        size_t pk_avail = max_bytes - body.size() - close_wrap.size() - pk_open.size() - pk_close.size();
        std::string pk_inner;
        if (pk_avail >= 10) {
            std::string esc_more = fit_escaped_utf8(more_text, std::min<size_t>(26, pk_avail), nullptr, true);
            size_t left_for_lv = (pk_avail > esc_more.size()) ? (pk_avail - esc_more.size()) : 0;
            std::string esc_pl, esc_pv;
            if (left_for_lv > pk_sep.size() + 6 && !peek_label.empty()) {
                size_t lv_avail = left_for_lv - pk_sep.size();
                size_t full_pl = html_escape(peek_label).size();
                size_t full_pv = html_escape(peek_value).size();
                if (!peek_value.empty() && full_pl + pk_sep.size() + full_pv <= lv_avail) {
                    esc_pl = html_escape(peek_label);
                    esc_pv = html_escape(peek_value);
                } else if (!peek_value.empty() && lv_avail > pk_sep.size() + 16) {
                    size_t pv_cap = std::min<size_t>(16, (lv_avail - pk_sep.size()) / 3);
                    esc_pv = fit_escaped_utf8(peek_value, pv_cap, nullptr, true);
                    esc_pl = fit_escaped_utf8(peek_label, lv_avail - pk_sep.size() - esc_pv.size(), nullptr, true);
                } else {
                    esc_pl = fit_escaped_utf8(peek_label, lv_avail, nullptr, true);
                }
            }
            if (!esc_pl.empty()) pk_inner += esc_pl;
            if (!esc_pv.empty()) {
                if (!pk_inner.empty()) pk_inner += pk_sep;
                pk_inner += esc_pv;
            }
            if (!esc_more.empty()) {
                if (!pk_inner.empty()) pk_inner += pk_sep;
                pk_inner += esc_more;
            }
        }
        if (!pk_inner.empty() &&
            body.size() + pk_open.size() + pk_inner.size() + pk_close.size() + close_wrap.size() <= max_bytes) {
            body += pk_open + pk_inner + pk_close;
        }
    }

    body += close_wrap;
    return body;
}

inline std::string build_menu_footer_html(const std::string& toast,
                                          const std::string& selected_desc,
                                          const std::string& menu_footer,
                                          size_t max_bytes = 447,
                                          MenuTone tone = MenuTone::Info,
                                          int top_sz = 23,
                                          int bot_sz = 21) {
    const std::string open_wrap = "<p align=\"left\"><font face=\"$font0\">";
    const char* top_color = "#F3F7FA";
    const bool has_toast = !toast.empty();
    const MenuTone eff_tone = (has_toast && tone == MenuTone::Info) ? MenuTone::Success : tone;
    switch (eff_tone) {
        case MenuTone::Success: top_color = "#65DBA2"; break;
        case MenuTone::Warning: top_color = "#FFD28A"; break;
        case MenuTone::Error:   top_color = "#FF7D89"; break;
        default:                top_color = "#F3F7FA"; break;
    }
    const std::string top_open = std::string(eff_tone != MenuTone::Info ? "<font face=\"$font1\" size=\""
                                                                        : "<font size=\"") +
                                 std::to_string(top_sz) + "\" color=\"" + top_color + "\">";
    const std::string mid = "</font><br/><font size=\"" + std::to_string(bot_sz) + "\" color=\"#BDCADA\">";
    const std::string close_wrap = "</font></font></p>";
    const size_t fixed = open_wrap.size() + top_open.size() + mid.size() + close_wrap.size();
    if (fixed >= max_bytes) return {};
    const std::string& top_raw = has_toast ? toast : selected_desc;
    std::string esc_top, esc_bot;
    allocate_bilingual_pair(top_raw, menu_footer, max_bytes - fixed, 32, 54, esc_top, esc_bot);
    return open_wrap + top_open + esc_top + mid + esc_bot + close_wrap;
}

} // namespace vicehud_html
