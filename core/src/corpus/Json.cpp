#include "cs/corpus/Json.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>

namespace cs::json
{

double Value::asNumber(double def) const
{
    if (auto* d = std::get_if<double>(&v))
        return *d;
    if (auto* b = std::get_if<bool>(&v))
        return *b ? 1.0 : 0.0;
    return def;
}

bool Value::asBool(bool def) const
{
    if (auto* b = std::get_if<bool>(&v))
        return *b;
    if (auto* d = std::get_if<double>(&v))
        return *d != 0.0;
    return def;
}

std::string Value::asString(const std::string& def) const
{
    if (auto* s = std::get_if<std::string>(&v))
        return *s;
    return def;
}

namespace
{
const Value::Array kEmptyArray;
const Value::Object kEmptyObject;
} // namespace

const Value::Array& Value::asArray() const
{
    if (auto* a = std::get_if<Array>(&v))
        return *a;
    return kEmptyArray;
}

const Value::Object& Value::asObject() const
{
    if (auto* o = std::get_if<Object>(&v))
        return *o;
    return kEmptyObject;
}

Value::Array& Value::asArray()
{
    if (!isArray())
        v = Array {};
    return std::get<Array>(v);
}

Value::Object& Value::asObject()
{
    if (!isObject())
        v = Object {};
    return std::get<Object>(v);
}

const Value* Value::find(std::string_view key) const
{
    for (const auto& [k, val] : asObject())
        if (k == key)
            return &val;
    return nullptr;
}

Value& Value::set(std::string key, Value value)
{
    auto& o = asObject();
    for (auto& [k, val] : o)
        if (k == key)
        {
            val = std::move(value);
            return val;
        }
    o.emplace_back(std::move(key), std::move(value));
    return o.back().second;
}

void Value::push(Value value)
{
    asArray().push_back(std::move(value));
}

namespace
{

void escape(std::string& out, const std::string& s)
{
    out += '"';
    for (unsigned char c : s)
    {
        switch (c)
        {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20)
                {
                    char buf[8];
                    std::snprintf(buf, sizeof buf, "\\u%04x", c);
                    out += buf;
                }
                else
                    out += char(c);
        }
    }
    out += '"';
}

void newline(std::string& out, int indent, int level)
{
    if (indent <= 0)
        return;
    out += '\n';
    out.append(size_t(indent * level), '\t');
}

} // namespace

void Value::dumpTo(std::string& out, int indent, int level) const
{
    if (isNull())
        out += "null";
    else if (auto* b = std::get_if<bool>(&v))
        out += *b ? "true" : "false";
    else if (auto* d = std::get_if<double>(&v))
    {
        if (!std::isfinite(*d))
            out += "0";
        else if (*d == std::floor(*d) && std::abs(*d) < 1e15)
            out += std::to_string((long long)*d);
        else
        {
            char buf[32];
            std::snprintf(buf, sizeof buf, "%.9g", *d);
            out += buf;
        }
    }
    else if (auto* s = std::get_if<std::string>(&v))
        escape(out, *s);
    else if (auto* a = std::get_if<Array>(&v))
    {
        // Array di soli numeri su una riga: i file restano leggibili.
        bool flat = true;
        for (const auto& e : *a)
            flat = flat && (e.isNumber() || e.isBool() || e.isNull());
        out += '[';
        for (size_t i = 0; i < a->size(); ++i)
        {
            if (i)
                out += flat ? ", " : ",";
            if (!flat)
                newline(out, indent, level + 1);
            (*a)[i].dumpTo(out, indent, level + 1);
        }
        if (!flat && !a->empty())
            newline(out, indent, level);
        out += ']';
    }
    else if (auto* o = std::get_if<Object>(&v))
    {
        out += '{';
        for (size_t i = 0; i < o->size(); ++i)
        {
            if (i)
                out += ',';
            newline(out, indent, level + 1);
            escape(out, (*o)[i].first);
            out += indent > 0 ? " : " : ":";
            (*o)[i].second.dumpTo(out, indent, level + 1);
        }
        if (!o->empty())
            newline(out, indent, level);
        out += '}';
    }
}

std::string Value::dump(int indent) const
{
    std::string out;
    dumpTo(out, indent, 0);
    return out;
}

namespace
{

struct Parser
{
    std::string_view t;
    size_t p = 0;

    [[noreturn]] void fail(const char* what) const
    {
        throw std::runtime_error(std::string(what) + " at offset " + std::to_string(p));
    }

    void ws()
    {
        while (p < t.size() && (t[p] == ' ' || t[p] == '\n' || t[p] == '\r' || t[p] == '\t'))
            ++p;
    }

    bool lit(std::string_view s)
    {
        if (t.substr(p, s.size()) == s)
        {
            p += s.size();
            return true;
        }
        return false;
    }

    static void utf8(std::string& out, unsigned cp)
    {
        if (cp < 0x80)
            out += char(cp);
        else if (cp < 0x800)
        {
            out += char(0xC0 | (cp >> 6));
            out += char(0x80 | (cp & 0x3F));
        }
        else if (cp < 0x10000)
        {
            out += char(0xE0 | (cp >> 12));
            out += char(0x80 | ((cp >> 6) & 0x3F));
            out += char(0x80 | (cp & 0x3F));
        }
        else
        {
            out += char(0xF0 | (cp >> 18));
            out += char(0x80 | ((cp >> 12) & 0x3F));
            out += char(0x80 | ((cp >> 6) & 0x3F));
            out += char(0x80 | (cp & 0x3F));
        }
    }

    unsigned hex4()
    {
        if (p + 4 > t.size())
            fail("bad \\u escape");
        unsigned v = 0;
        for (int i = 0; i < 4; ++i)
        {
            const char c = t[p++];
            v <<= 4;
            if (c >= '0' && c <= '9') v |= unsigned(c - '0');
            else if (c >= 'a' && c <= 'f') v |= unsigned(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') v |= unsigned(c - 'A' + 10);
            else fail("bad \\u escape");
        }
        return v;
    }

    std::string str()
    {
        if (t[p] != '"')
            fail("expected string");
        ++p;
        std::string out;
        while (p < t.size() && t[p] != '"')
        {
            char c = t[p++];
            if (c != '\\')
            {
                out += c;
                continue;
            }
            if (p >= t.size())
                fail("bad escape");
            c = t[p++];
            switch (c)
            {
                case '"': out += '"'; break;
                case '\\': out += '\\'; break;
                case '/': out += '/'; break;
                case 'b': out += '\b'; break;
                case 'f': out += '\f'; break;
                case 'n': out += '\n'; break;
                case 'r': out += '\r'; break;
                case 't': out += '\t'; break;
                case 'u':
                {
                    unsigned cp = hex4();
                    if (cp >= 0xD800 && cp < 0xDC00 && lit("\\u"))
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (hex4() - 0xDC00);
                    utf8(out, cp);
                    break;
                }
                default: fail("bad escape");
            }
        }
        if (p >= t.size())
            fail("unterminated string");
        ++p;
        return out;
    }

    Value value(int depth)
    {
        if (depth > 256)
            fail("too deep");
        ws();
        if (p >= t.size())
            fail("unexpected end");
        const char c = t[p];
        if (c == '{')
        {
            ++p;
            Value o = Value::object();
            ws();
            if (p < t.size() && t[p] == '}')
            {
                ++p;
                return o;
            }
            for (;;)
            {
                ws();
                std::string k = str();
                ws();
                if (p >= t.size() || t[p] != ':')
                    fail("expected ':'");
                ++p;
                o.asObject().emplace_back(std::move(k), value(depth + 1));
                ws();
                if (p < t.size() && t[p] == ',')
                {
                    ++p;
                    continue;
                }
                if (p < t.size() && t[p] == '}')
                {
                    ++p;
                    return o;
                }
                fail("expected ',' or '}'");
            }
        }
        if (c == '[')
        {
            ++p;
            Value a = Value::array();
            ws();
            if (p < t.size() && t[p] == ']')
            {
                ++p;
                return a;
            }
            for (;;)
            {
                a.asArray().push_back(value(depth + 1));
                ws();
                if (p < t.size() && t[p] == ',')
                {
                    ++p;
                    continue;
                }
                if (p < t.size() && t[p] == ']')
                {
                    ++p;
                    return a;
                }
                fail("expected ',' or ']'");
            }
        }
        if (c == '"')
            return Value(str());
        if (lit("true"))
            return Value(true);
        if (lit("false"))
            return Value(false);
        if (lit("null"))
            return Value();

        const std::string num(t.substr(p, std::min<size_t>(64, t.size() - p)));
        char* end = nullptr;
        const double d = std::strtod(num.c_str(), &end);
        if (end == num.c_str())
            fail("unexpected character");
        p += size_t(end - num.c_str());
        return Value(d);
    }
};

} // namespace

std::optional<Value> parse(std::string_view text, std::string* error)
{
    try
    {
        Parser ps { text };
        Value v = ps.value(0);
        ps.ws();
        if (ps.p != text.size())
            ps.fail("trailing characters");
        return v;
    }
    catch (const std::exception& e)
    {
        if (error)
            *error = e.what();
        return std::nullopt;
    }
}

} // namespace cs::json
