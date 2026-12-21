// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include <cstdint>
#include <cstdio>
#include <string>

// Escrita mínima de JSON (uma mensagem por linha na saída padrão)
class Json
{
public:
    static std::string quote(const std::string &s)
    {
        std::string out = "\"";
        for (const char c : s) {
            switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\t': out += "\\t"; break;
            default:
                if (static_cast<unsigned char>(c) < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof buf, "\\u%04x", c);
                    out += buf;
                } else {
                    out += c;
                }
            }
        }
        return out + "\"";
    }

    Json &str(const char *key, const std::string &v) { return raw(key, quote(v)); }
    Json &str(const char *key, const char *v) { return raw(key, quote(v ? v : "")); }
    Json &num(const char *key, int64_t v) { return raw(key, std::to_string(v)); }
    Json &flag(const char *key, bool v) { return raw(key, v ? "true" : "false"); }
    Json &raw(const char *key, const std::string &v)
    {
        m_body += (m_body.empty() ? "" : ",") + quote(key) + ":" + v;
        return *this;
    }
    std::string text() const { return "{" + m_body + "}"; }
    void print() const
    {
        std::printf("%s\n", text().c_str());
        std::fflush(stdout);
    }

private:
    std::string m_body;
};

class JsonList
{
public:
    void add(const std::string &item) { m_body += (m_body.empty() ? "" : ",") + item; }
    std::string text() const { return "[" + m_body + "]"; }

private:
    std::string m_body;
};
