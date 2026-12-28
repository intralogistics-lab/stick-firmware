// PC 에서 모드 로직만 컴파일해 시험하기 위한 최소한의 Arduino 흉내.
#pragma once
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

extern uint32_t fakeMillis;
inline uint32_t millis() { return fakeMillis; }
inline void delay(uint32_t ms) { fakeMillis += ms; }
inline long random(long lo, long hi) { return lo + (hi - lo) / 2; }
using std::isnan;
using std::max;
using std::min;
#define constrain(v, lo, hi) ((v) < (lo) ? (lo) : ((v) > (hi) ? (hi) : (v)))
#define PROGMEM
#define FPSTR(x) (x)

class String {
 public:
  std::string s;
  String() {}
  String(const char* c) : s(c ? c : "") {}
  String(const std::string& c) : s(c) {}
  String(int v) : s(std::to_string(v)) {}
  String(unsigned v) : s(std::to_string(v)) {}
  String(long v) : s(std::to_string(v)) {}
  String(float v, int digits) { char b[32]; snprintf(b, sizeof(b), "%.*f", digits, v); s = b; }
  const char* c_str() const { return s.c_str(); }
  size_t length() const { return s.size(); }
  bool isEmpty() const { return s.empty(); }
  void trim() {
    while (!s.empty() && isspace((unsigned char)s.back())) s.pop_back();
    size_t i = 0;
    while (i < s.size() && isspace((unsigned char)s[i])) i++;
    s.erase(0, i);
  }
  void toUpperCase() { for (auto& c : s) c = toupper((unsigned char)c); }
  String substring(size_t from, size_t to = std::string::npos) const {
    if (from >= s.size()) return String();
    return String(s.substr(from, to == std::string::npos ? to : to - from));
  }
  bool endsWith(const char* x) const { size_t n = strlen(x); return s.size() >= n && s.compare(s.size() - n, n, x) == 0; }
  bool startsWith(const char* x) const { return s.rfind(x, 0) == 0; }
  int indexOf(const String& x) const { size_t p = s.find(x.s); return p == std::string::npos ? -1 : (int)p; }
  char operator[](size_t i) const { return s[i]; }
  bool operator==(const String& o) const { return s == o.s; }
  bool operator==(const char* o) const { return s == o; }
  bool operator!=(const String& o) const { return s != o.s; }
  bool operator!=(const char* o) const { return s != o; }
  String& operator+=(const String& o) { s += o.s; return *this; }
  String& operator+=(const char* o) { s += o; return *this; }
  String& operator+=(char c) { s += c; return *this; }
  bool concat(const char* p, size_t n) { s.append(p, n); return true; }
  bool concat(const char* p) { s += p; return true; }
  bool concat(char c) { s += c; return true; }
  bool reserve(size_t) { return true; }
};
inline String operator+(const String& a, const String& b) { return String(a.s + b.s); }
inline String operator+(const String& a, const char* b) { return String(a.s + b); }
inline String operator+(const char* a, const String& b) { return String(std::string(a) + b.s); }

struct SerialStub {
  void begin(int) {}
  void printf(const char*, ...) {}
  void println(const char*) {}
};
extern SerialStub Serial;
