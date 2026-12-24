#pragma once
#include <cctype>
#include <cmath>
#include <iomanip>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace aether {

// Lightweight zero-dependency JSON DOM for text-first scenes and AI-agent API
struct Json {
    enum Type { Null, Bool, Number, String, Array, Object };
    Type type = Null;
    bool bval = false;
    double nval = 0.0;
    std::string sval;
    std::vector<Json> aval;
    std::map<std::string, Json> oval;

    Json() = default;
    Json(std::nullptr_t) : type(Null) {}
    Json(bool b) : type(Bool), bval(b) {}
    Json(int v) : type(Number), nval(double(v)) {}
    Json(double v) : type(Number), nval(v) {}
    Json(float v) : type(Number), nval(double(v)) {}
    Json(const char* s) : type(String), sval(s ? s : "") {}
    Json(std::string s) : type(String), sval(std::move(s)) {}

    static Json array() { Json j; j.type = Array; return j; }
    static Json object() { Json j; j.type = Object; return j; }

    bool isNull() const { return type == Null; }
    bool isBool() const { return type == Bool; }
    bool isNumber() const { return type == Number; }
    bool isString() const { return type == String; }
    bool isArray() const { return type == Array; }
    bool isObject() const { return type == Object; }

    bool has(const std::string& k) const { return type == Object && oval.find(k) != oval.end(); }
    const Json* get(const std::string& k) const {
        if (type != Object) return nullptr;
        auto it = oval.find(k);
        return (it != oval.end()) ? &it->second : nullptr;
    }
    bool isArr() const { return isArray(); }
    bool isObj() const { return isObject(); }

    const Json& operator[](const std::string& k) const {
        static const Json nullJson;
        if (type != Object) return nullJson;
        auto it = oval.find(k);
        return it != oval.end() ? it->second : nullJson;
    }

    Json& operator[](const std::string& k) {
        if (type != Object) { type = Object; oval.clear(); }
        return oval[k];
    }

    const Json& at(size_t i) const {
        static const Json nullJson;
        return (type == Array && i < aval.size()) ? aval[i] : nullJson;
    }

    double asNum(double def = 0.0) const { return type == Number ? nval : def; }
    float asFloat(float def = 0.0f) const { return type == Number ? float(nval) : def; }
    int asInt(int def = 0) const { return type == Number ? int(std::lround(nval)) : def; }
    bool asBool(bool def = false) const { return type == Bool ? bval : def; }
    std::string asStr(const std::string& def = "") const { return type == String ? sval : def; }

    void push(Json v) {
        if (type != Array) { type = Array; aval.clear(); }
        aval.push_back(std::move(v));
    }

    static std::string escape(const std::string& s) {
        std::string out = "\"";
        for (char c : s) {
            switch (c) {
                case '\"': out += "\\\""; break;
                case '\\': out += "\\\\"; break;
                case '\n': out += "\\n"; break;
                case '\r': out += "\\r"; break;
                case '\t': out += "\\t"; break;
                default: out += c; break;
            }
        }
        out += "\"";
        return out;
    }

    std::string dump(int indent = -1, int depth = 0) const {
        std::ostringstream oss;
        auto pad = [&](int d) {
            if (indent >= 0) oss << std::string(size_t(d * indent), ' ');
        };
        switch (type) {
            case Null: oss << "null"; break;
            case Bool: oss << (bval ? "true" : "false"); break;
            case Number: {
                if (!std::isfinite(nval)) oss << "0";
                else {
                    oss << std::setprecision(6) << nval;
                }
                break;
            }
            case String: oss << escape(sval); break;
            case Array: {
                oss << "[";
                for (size_t i = 0; i < aval.size(); ++i) {
                    if (i > 0) oss << ",";
                    if (indent >= 0) { oss << "\n"; pad(depth + 1); }
                    oss << aval[i].dump(indent, depth + 1);
                }
                if (!aval.empty() && indent >= 0) { oss << "\n"; pad(depth); }
                oss << "]";
                break;
            }
            case Object: {
                oss << "{";
                size_t i = 0;
                for (const auto& [k, v] : oval) {
                    if (i++ > 0) oss << ",";
                    if (indent >= 0) { oss << "\n"; pad(depth + 1); }
                    oss << escape(k) << (indent >= 0 ? ": " : ":") << v.dump(indent, depth + 1);
                }
                if (!oval.empty() && indent >= 0) { oss << "\n"; pad(depth); }
                oss << "}";
                break;
            }
        }
        return oss.str();
    }

    struct Parser {
        const std::string& s;
        size_t i = 0;

        void skipWs() {
            while (i < s.size()) {
                if (std::isspace((unsigned char)s[i])) { ++i; continue; }
                // Allow // comments for LLM-friendly editing
                if (i + 1 < s.size() && s[i] == '/' && s[i + 1] == '/') {
                    while (i < s.size() && s[i] != '\n') ++i;
                    continue;
                }
                break;
            }
        }

        Json parseVal() {
            skipWs();
            if (i >= s.size()) throw std::runtime_error("Unexpected end of JSON");
            char c = s[i];
            if (c == '{') return parseObj();
            if (c == '[') return parseArr();
            if (c == '"') return Json(parseStr());
            if (c == 't' && s.compare(i, 4, "true") == 0) { i += 4; return Json(true); }
            if (c == 'f' && s.compare(i, 5, "false") == 0) { i += 5; return Json(false); }
            if (c == 'n' && s.compare(i, 4, "null") == 0) { i += 4; return Json(nullptr); }
            if (c == '-' || std::isdigit((unsigned char)c)) return parseNum();
            throw std::runtime_error(std::string("Unexpected JSON char: ") + c);
        }

        std::string parseStr() {
            ++i; // skip '"'
            std::string out;
            while (i < s.size()) {
                char c = s[i++];
                if (c == '"') return out;
                if (c == '\\' && i < s.size()) {
                    char e = s[i++];
                    switch (e) {
                        case '"': out += '"'; break;
                        case '\\': out += '\\'; break;
                        case '/': out += '/'; break;
                        case 'n': out += '\n'; break;
                        case 'r': out += '\r'; break;
                        case 't': out += '\t'; break;
                        default: out += e; break;
                    }
                } else {
                    out += c;
                }
            }
            throw std::runtime_error("Unterminated JSON string");
        }

        Json parseNum() {
            size_t start = i;
            if (s[i] == '-') ++i;
            while (i < s.size() && (std::isdigit((unsigned char)s[i]) || s[i] == '.' ||
                   s[i] == 'e' || s[i] == 'E' || s[i] == '+' || s[i] == '-')) {
                if ((s[i] == '+' || s[i] == '-') && i > start && s[i - 1] != 'e' && s[i - 1] != 'E') break;
                ++i;
            }
            double val = std::stod(s.substr(start, i - start));
            return Json(val);
        }

        Json parseArr() {
            ++i; // '['
            Json arr = Json::array();
            skipWs();
            if (i < s.size() && s[i] == ']') { ++i; return arr; }
            while (i < s.size()) {
                arr.push(parseVal());
                skipWs();
                if (i < s.size() && s[i] == ',') { ++i; skipWs(); if (i < s.size() && s[i] == ']') { ++i; return arr; } continue; }
                if (i < s.size() && s[i] == ']') { ++i; return arr; }
                throw std::runtime_error("Expected ',' or ']' in JSON array");
            }
            throw std::runtime_error("Unterminated JSON array");
        }

        Json parseObj() {
            ++i; // '{'
            Json obj = Json::object();
            skipWs();
            if (i < s.size() && s[i] == '}') { ++i; return obj; }
            while (i < s.size()) {
                skipWs();
                if (i >= s.size() || s[i] != '"') throw std::runtime_error("Expected string key in JSON object");
                std::string k = parseStr();
                skipWs();
                if (i >= s.size() || s[i] != ':') throw std::runtime_error("Expected ':' in JSON object");
                ++i;
                obj[k] = parseVal();
                skipWs();
                if (i < s.size() && s[i] == ',') { ++i; skipWs(); if (i < s.size() && s[i] == '}') { ++i; return obj; } continue; }
                if (i < s.size() && s[i] == '}') { ++i; return obj; }
                throw std::runtime_error("Expected ',' or '}' in JSON object");
            }
            throw std::runtime_error("Unterminated JSON object");
        }
    };

    static Json parse(const std::string& text) {
        Parser p{text, 0};
        return p.parseVal();
    }
};

using JsonValue = Json;
inline bool parseJson(const std::string& text, Json& out, std::string& err) {
    try { out = Json::parse(text); return true; }
    catch (const std::exception& ex) { err = ex.what(); return false; }
}
} // namespace aether
