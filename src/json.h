#pragma once
#include "common.h"

// Minimal JSON reader (enough for the driver catalog). Strings are UTF-16.
namespace json {

struct Value {
    enum Type { Null, Bool, Number, String, Array, Object } type = Null;
    bool b = false;
    double n = 0;
    std::wstring s;
    std::vector<Value> arr;                 // Array items
    std::vector<std::wstring> keys;         // Object keys (parallel to vals)
    std::vector<Value> vals;                // Object values

    const Value* Get(const std::wstring& key) const {
        for (size_t i = 0; i < keys.size(); ++i) if (keys[i] == key) return &vals[i];
        return nullptr;
    }
    std::wstring Str(const std::wstring& key, const std::wstring& def = L"") const {
        const Value* v = Get(key);
        return (v && v->type == String) ? v->s : def;
    }
    double Num(const std::wstring& key, double def = 0) const {
        const Value* v = Get(key);
        return (v && v->type == Number) ? v->n : def;
    }
};

class Parser {
public:
    explicit Parser(const std::wstring& text) : s_(text) {}
    bool Parse(Value& out) {
        out = Val(0);
        Ws();
        return ok_ && i_ == s_.size();
    }

private:
    void Ws() { while (i_ < s_.size() && (s_[i_] == L' ' || s_[i_] == L'\t' || s_[i_] == L'\r' || s_[i_] == L'\n')) ++i_; }

    Value Val(int depth) {
        Value v;
        Ws();
        if (!ok_ || i_ >= s_.size() || depth > 64) { ok_ = false; return v; }
        wchar_t c = s_[i_];
        if (c == L'{') return Obj(depth);
        if (c == L'[') return Arr(depth);
        if (c == L'"') { v.type = Value::String; v.s = Str(); return v; }
        if (s_.compare(i_, 4, L"true") == 0) { i_ += 4; v.type = Value::Bool; v.b = true; return v; }
        if (s_.compare(i_, 5, L"false") == 0) { i_ += 5; v.type = Value::Bool; return v; }
        if (s_.compare(i_, 4, L"null") == 0) { i_ += 4; return v; }
        // number
        size_t start = i_;
        while (i_ < s_.size() && (iswdigit(s_[i_]) || s_[i_] == L'-' || s_[i_] == L'+' || s_[i_] == L'.' || s_[i_] == L'e' || s_[i_] == L'E')) ++i_;
        if (start == i_) { ok_ = false; return v; }
        v.type = Value::Number;
        v.n = _wtof(s_.substr(start, i_ - start).c_str());
        return v;
    }

    std::wstring Str() {
        std::wstring r;
        ++i_;   // opening quote
        while (i_ < s_.size() && s_[i_] != L'"') {
            wchar_t c = s_[i_++];
            if (c != L'\\') { r.push_back(c); continue; }
            if (i_ >= s_.size()) { ok_ = false; return r; }
            wchar_t e = s_[i_++];
            switch (e) {
                case L'n': r.push_back(L'\n'); break;
                case L't': r.push_back(L'\t'); break;
                case L'r': r.push_back(L'\r'); break;
                case L'b': r.push_back(L'\b'); break;
                case L'f': r.push_back(L'\f'); break;
                case L'u': {
                    if (i_ + 4 > s_.size()) { ok_ = false; return r; }
                    r.push_back((wchar_t)wcstoul(s_.substr(i_, 4).c_str(), nullptr, 16));
                    i_ += 4;
                    break;
                }
                default: r.push_back(e); break;   // \" \\ \/
            }
        }
        if (i_ >= s_.size()) { ok_ = false; return r; }
        ++i_;   // closing quote
        return r;
    }

    Value Arr(int depth) {
        Value v;
        v.type = Value::Array;
        ++i_;
        Ws();
        if (i_ < s_.size() && s_[i_] == L']') { ++i_; return v; }
        while (ok_) {
            v.arr.push_back(Val(depth + 1));
            Ws();
            if (i_ < s_.size() && s_[i_] == L',') { ++i_; continue; }
            if (i_ < s_.size() && s_[i_] == L']') { ++i_; break; }
            ok_ = false;
        }
        return v;
    }

    Value Obj(int depth) {
        Value v;
        v.type = Value::Object;
        ++i_;
        Ws();
        if (i_ < s_.size() && s_[i_] == L'}') { ++i_; return v; }
        while (ok_) {
            Ws();
            if (i_ >= s_.size() || s_[i_] != L'"') { ok_ = false; break; }
            std::wstring key = Str();
            Ws();
            if (i_ >= s_.size() || s_[i_] != L':') { ok_ = false; break; }
            ++i_;
            v.keys.push_back(key);
            v.vals.push_back(Val(depth + 1));
            Ws();
            if (i_ < s_.size() && s_[i_] == L',') { ++i_; continue; }
            if (i_ < s_.size() && s_[i_] == L'}') { ++i_; break; }
            ok_ = false;
        }
        return v;
    }

    const std::wstring& s_;
    size_t i_ = 0;
    bool ok_ = true;
};

inline bool Parse(const std::wstring& text, Value& out) {
    Parser p(text);
    return p.Parse(out);
}

}  // namespace json
