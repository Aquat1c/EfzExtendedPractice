#pragma once
#include "game/mission/mission_movedata.h"
#include "game/mission/move_notation_tables.h"
#include "game/move_list_notes.h"
#include <cctype>
#include <regex>
#include <string>
#include <vector>

namespace MoveList {

enum class Group { Normal, Command, Dash, Throw, Special, Super, Movement, Other };
constexpr int kGroupCount = 8;

inline std::string BaseNote(const char* note) {
    std::string s = note ? note : "";
    const size_t cut = s.find(" (");
    return cut == std::string::npos ? s : s.substr(0, cut);
}

inline bool Shown(const Mission::MoveNames::MoveNote& move) {
    using Mission::MoveNames::MoveRole;
    return !Mission::MoveNames::HasRole(move.role, MoveRole::AutomaticPhase)
        && !Mission::MoveNames::HasRole(move.role, MoveRole::InternalPhase);
}

inline Group Classify(const char* note, Mission::MoveData::Cls cls) {
    using Cls = Mission::MoveData::Cls;
    std::string full = note ? note : "";
    for (char& c : full) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (full.find("throw") != std::string::npos) return Group::Throw;
    const std::string s = BaseNote(note);
    static const std::regex movement(R"(^(dj|j\.)?([1-9]|66|44)$|^(j\.)?IC$)");
    static const std::regex dash(R"(^(66|662|664|44)[ABC]$|^66~j\.[ABC]$)");
    static const std::regex normal(R"(^(c\.|f\.)?[25][ABC]$|^(j\.|dj\.)[ABC]$)");
    static const std::regex command(R"(^(j\.|c\.|f\.)?[1-9][ABC]$|^(c\.|f\.)?5[ABC]~[ABC]$)");
    if (std::regex_match(s, movement)) return Group::Movement;
    if (std::regex_match(s, dash)) return Group::Dash;
    if (std::regex_match(s, normal)) return Group::Normal;
    if (std::regex_match(s, command)) return Group::Command;
    if (cls == Cls::Super) return Group::Super;
    if (cls == Cls::Special) return Group::Special;
    int digits = 0;
    for (char c : s) {
        if (c >= '0' && c <= '9') ++digits;
        else if (c == ' ' || c == '~' || c == '/' || c == '>') break;
    }
    if (digits >= 6 || s.find("FM") != std::string::npos) return Group::Super;
    if (digits >= 2 || s.find('S') != std::string::npos) return Group::Special;
    return Group::Other;
}

inline const char* ListLabel(const std::string& resource, int table, int id) {
    if (const Move* m = FindMove(resource.c_str(), table, id)) return m->row;
    const auto* note = Mission::MoveNames::Find(resource.c_str(), static_cast<short>(id));
    return note && note->note && *note->note && Shown(*note) ? note->note : nullptr;
}

inline bool StartsInTable(const std::string& resource, int table, int id) {
    if (resource == "ikumi") {
        if (table == 0) return id < 318 || id > 320;
        return !((id >= 250 && id <= 252) || id == 254 || id == 255 || id == 257 || id == 258 ||
                 id == 266 || id == 267 || id == 272 || id == 273 || (id >= 279 && id <= 281) ||
                 (id >= 309 && id <= 317) || id == 321);
    }
    if (resource != "nanase") return true;
    if (table == 0) return id != 299 && (id < 303 || id > 305);
    return !((id >= 252 && id <= 261) || id == 263 || id == 264 || (id >= 300 && id <= 302) || (id >= 306 && id <= 310));
}

inline std::vector<std::string> LabelNotations(const char* label) {
    std::vector<std::string> out;
    if (!label) return out;
    const std::string text = label;
    if (text.rfind("FM", 0) == 0) out.push_back("FM");
    static const std::regex token(R"((\(j\.\)|j\.)?(\d+)([ABC](?:/[ABC])*))");
    for (std::sregex_iterator it(text.begin(), text.end(), token), end; it != end; ++it) {
        const std::string prefix = (*it)[1], digits = (*it)[2], letters = (*it)[3];
        for (char c : letters) {
            if (c == '/') continue;
            const std::string move = digits + c;
            if (prefix != "j.") out.push_back(move);
            if (!prefix.empty()) out.push_back("j." + move);
        }
    }
    return out;
}

}
