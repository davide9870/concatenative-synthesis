#pragma once

// JSON minimo per i file di corpus (core/ non dipende da JUCE). Le chiavi degli oggetti
// mantengono l'ordine d'inserimento, come nei dict di Max.

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace cs::json
{

class Value
{
public:
    using Array = std::vector<Value>;
    using Object = std::vector<std::pair<std::string, Value>>;

    Value() = default;                 // null
    Value(std::nullptr_t) {}
    Value(bool b) : v(b) {}
    Value(double d) : v(d) {}
    Value(int i) : v(double(i)) {}
    Value(long long i) : v(double(i)) {}
    Value(const char* s) : v(std::string(s)) {}
    Value(std::string s) : v(std::move(s)) {}
    Value(Array a) : v(std::move(a)) {}
    Value(Object o) : v(std::move(o)) {}

    static Value object() { return Value(Object {}); }
    static Value array() { return Value(Array {}); }

    bool isNull() const { return std::holds_alternative<std::monostate>(v); }
    bool isBool() const { return std::holds_alternative<bool>(v); }
    bool isNumber() const { return std::holds_alternative<double>(v); }
    bool isString() const { return std::holds_alternative<std::string>(v); }
    bool isArray() const { return std::holds_alternative<Array>(v); }
    bool isObject() const { return std::holds_alternative<Object>(v); }

    double asNumber(double def = 0.0) const;
    bool asBool(bool def = false) const;
    std::string asString(const std::string& def = {}) const;
    const Array& asArray() const;
    const Object& asObject() const;
    Array& asArray();
    Object& asObject();

    // Oggetto: accesso per chiave (nullptr se assente).
    const Value* find(std::string_view key) const;
    // Oggetto: inserisce o sostituisce.
    Value& set(std::string key, Value value);
    // Array: aggiunge in fondo.
    void push(Value value);

    std::string dump(int indent = 1) const; // indent 0 = compatto

private:
    std::variant<std::monostate, bool, double, std::string, Array, Object> v;
    void dumpTo(std::string& out, int indent, int level) const;
};

// Analizza un testo JSON; nullopt se non è valido (error riceve il motivo).
std::optional<Value> parse(std::string_view text, std::string* error = nullptr);

} // namespace cs::json
