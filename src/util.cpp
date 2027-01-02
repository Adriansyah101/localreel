#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>

#include "core.hpp"

std::string lower_ascii(std::string s) {
  for (char& c : s)
    if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
  return s;
}

bool ieq(std::string_view a, std::string_view b) {
  if (a.size() != b.size()) return false;
  for (std::size_t i = 0; i < a.size(); i++) {
    char x = a[i], y = b[i];
    if (x >= 'A' && x <= 'Z') x = char(x - 'A' + 'a');
    if (y >= 'A' && y <= 'Z') y = char(y - 'A' + 'a');
    if (x != y) return false;
  }
  return true;
}

bool is_hex16(std::string_view s) {
  if (s.size() != 16) return false;
  for (char c : s)
    if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
  return true;
}

std::string ext_lower(std::string_view name) {
  std::size_t slash = name.find_last_of('/');
  std::size_t dot = name.find_last_of('.');
  if (dot == std::string_view::npos || (slash != std::string_view::npos && dot < slash)) return {};
  return lower_ascii(std::string(name.substr(dot)));
}

const MediaType MEDIA_TYPES[] = {
    {".webm", "video/webm", D_WEBM},          {".mp4", "video/mp4", D_MP4},
    {".mkv", "video/x-matroska", D_OTHER_VIDEO}, {".avi", "video/x-msvideo", D_OTHER_VIDEO},
    {".mov", "video/quicktime", D_OTHER_VIDEO}, {".m4v", "video/mp4", D_OTHER_VIDEO},
    {".wmv", "video/x-ms-wmv", D_OTHER_VIDEO},  {".flv", "video/x-flv", D_OTHER_VIDEO},
    {".mp3", "audio/mpeg", D_AUDIO},           {".opus", "audio/ogg", D_AUDIO},
    {".ogg", "audio/ogg", D_AUDIO},            {".m4a", "audio/mp4", D_AUDIO},
    {".aac", "audio/aac", D_AUDIO},            {".wav", "audio/wav", D_AUDIO},
    {".flac", "audio/flac", D_AUDIO},          {".webp", "image/webp", D_ARTIST},
    {".jpg", "image/jpeg", D_ARTIST},          {".jpeg", "image/jpeg", D_ARTIST},
    {".png", "image/png", D_ARTIST},           {".avif", "image/avif", D_ARTIST},
    {".gif", "image/gif", D_ARTIST}};

const MediaType* media_type(std::string_view ext) {
  for (const MediaType& t : MEDIA_TYPES)
    if (ext == t.ext) return &t;
  return nullptr;
}

bool known_mime(std::string_view mime) {
  for (const MediaType& t : MEDIA_TYPES)
    if (mime == t.mime) return true;
  return false;
}

bool in_artist_tree(std::string_view origRel) {
  return ieq(origRel.substr(0, origRel.find('/')), ARTIST_DIR);
}

void put_utf8(std::string& s, std::uint32_t cp) {
  if (cp < 0x80) {
    s += char(cp);
  } else if (cp < 0x800) {
    s += char(0xC0 | (cp >> 6));
    s += char(0x80 | (cp & 0x3F));
  } else if (cp < 0x10000) {
    s += char(0xE0 | (cp >> 12));
    s += char(0x80 | ((cp >> 6) & 0x3F));
    s += char(0x80 | (cp & 0x3F));
  } else {
    s += char(0xF0 | (cp >> 18));
    s += char(0x80 | ((cp >> 12) & 0x3F));
    s += char(0x80 | ((cp >> 6) & 0x3F));
    s += char(0x80 | (cp & 0x3F));
  }
}

static std::uint32_t decode_at(std::string_view s, std::size_t i, std::size_t& len) {
  unsigned char c = (unsigned char)s[i];
  len = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 1;
  if (len == 1 || i + len > s.size()) {
    len = 1;
    return c;
  }
  std::uint32_t cp = c & (0x7F >> len);
  for (std::size_t k = 1; k < len; k++) cp = (cp << 6) | ((unsigned char)s[i + k] & 0x3F);
  return cp;
}

static bool is_trim_space(std::uint32_t cp) {
  return cp == ' ' || (cp >= 0x09 && cp <= 0x0D) || cp == 0x85 || cp == 0xA0 || cp == 0x1680 ||
         (cp >= 0x2000 && cp <= 0x200A) || cp == 0x2028 || cp == 0x2029 || cp == 0x202F ||
         cp == 0x205F || cp == 0x3000;
}

std::string clean_inline(std::string_view s) {
  std::string out;
  bool inRun = false;
  for (std::size_t i = 0; i < s.size();) {
    std::size_t len;
    std::uint32_t cp = decode_at(s, i, len);
    bool ctrl = cp == '\r' || cp == '\n' || cp == 0x2028 || cp == 0x2029 || cp <= 0x08 || cp == 0x0B ||
                cp == 0x0C || (cp >= 0x0E && cp <= 0x1F);
    if (ctrl) {
      if (!inRun) out += ' ';
      inRun = true;
    } else {
      out.append(s.substr(i, len));
      inRun = false;
    }
    i += len;
  }
  std::size_t b = 0, e = out.size();
  while (b < e) {
    std::size_t len;
    if (!is_trim_space(decode_at(out, b, len))) break;
    b += len;
  }
  while (e > b) {
    std::size_t start = e - 1;
    while (start > b && ((unsigned char)out[start] & 0xC0) == 0x80) start--;
    std::size_t len;
    if (!is_trim_space(decode_at(out, start, len))) break;
    e = start;
  }
  return out.substr(b, e - b);
}

std::string fmt_double(double v) {
  if (v == 0) return "0";
  char buf[512];
  for (int prec = 1; prec <= 17; prec++) {
    std::snprintf(buf, sizeof buf, "%.*g", prec, v);
    if (!std::strchr(buf, 'e') && std::strtod(buf, nullptr) == v) return buf;
  }
  std::snprintf(buf, sizeof buf, "%.6f", v);
  std::string s = buf;
  s.erase(s.find_last_not_of('0') + 1);
  if (s.back() == '.') s.pop_back();
  return s;
}

bool parse_double(std::string_view s, double& out) {
  while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r' || s.front() == '\n')) s.remove_prefix(1);
  while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r' || s.back() == '\n')) s.remove_suffix(1);
  if (s.empty() || s.size() > 60) return false;
  for (char c : s)
    if (!((c >= '0' && c <= '9') || c == '.' || c == '-' || c == '+' || c == 'e' || c == 'E')) return false;
  char buf[64];
  std::memcpy(buf, s.data(), s.size());
  buf[s.size()] = 0;
  char* end = nullptr;
  double v = std::strtod(buf, &end);
  if (end != buf + s.size() || !std::isfinite(v)) return false;
  out = v;
  return true;
}

namespace {

struct Sha256 {
  std::uint32_t h[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
  unsigned char buf[64];
  std::size_t used = 0;
  std::uint64_t total = 0;

  void block(const unsigned char* p) {
    static const std::uint32_t K[64] = {
        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
        0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
        0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
        0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
        0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
        0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
        0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
        0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
    auto rotr = [](std::uint32_t x, int n) { return (x >> n) | (x << (32 - n)); };
    std::uint32_t w[64];
    for (int i = 0; i < 16; i++)
      w[i] = (std::uint32_t(p[i * 4]) << 24) | (std::uint32_t(p[i * 4 + 1]) << 16) | (std::uint32_t(p[i * 4 + 2]) << 8) | p[i * 4 + 3];
    for (int i = 16; i < 64; i++) {
      std::uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
      std::uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
      w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    std::uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], k = h[7];
    for (int i = 0; i < 64; i++) {
      std::uint32_t t1 = k + (rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25)) + ((e & f) ^ (~e & g)) + K[i] + w[i];
      std::uint32_t t2 = (rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
      k = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
    }
    h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += k;
  }

  void update(const char* data, std::size_t len) {
    const unsigned char* p = reinterpret_cast<const unsigned char*>(data);
    total += len;
    if (used) {
      std::size_t take = std::min(len, sizeof buf - used);
      std::memcpy(buf + used, p, take);
      used += take;
      p += take;
      len -= take;
      if (used < sizeof buf) return;
      block(buf);
      used = 0;
    }
    for (; len >= 64; p += 64, len -= 64) block(p);
    std::memcpy(buf, p, len);
    used = len;
  }

  std::string hex(int words) {
    std::uint64_t bits = total * 8;
    char pad[72] = {char(0x80u)};
    std::size_t padLen = (used < 56 ? 56 : 120) - used;
    for (int i = 0; i < 8; i++) pad[padLen + std::size_t(i)] = char((bits >> ((7 - i) * 8)) & 0xFF);
    update(pad, padLen + 8);
    static const char* digits = "0123456789abcdef";
    std::string out;
    for (int i = 0; i < words; i++)
      for (int sh = 28; sh >= 0; sh -= 4) out += digits[(h[i] >> sh) & 0xF];
    return out;
  }
};

}

std::string sha256_hex16(std::string_view msg) {
  Sha256 s;
  s.update(msg.data(), msg.size());
  return s.hex(2);
}

std::string sha256_hex(std::string_view msg) {
  Sha256 s;
  s.update(msg.data(), msg.size());
  return s.hex(8);
}

std::string sha256_file_hex(const fs::path& p) {
  std::FILE* f = os::open_read(p);
  if (!f) return {};
  Sha256 s;
  std::vector<char> buf(1u << 20);
  std::size_t n;
  while ((n = std::fread(buf.data(), 1, buf.size(), f)) > 0) s.update(buf.data(), n);
  bool bad = std::ferror(f) != 0;
  std::fclose(f);
  return bad ? std::string() : s.hex(8);
}

std::string read_bytes(const fs::path& p) {
  std::FILE* f = os::open_read(p);
  if (!f) throw std::runtime_error("cannot open " + u8s(p));
  std::string s;
  char buf[65536];
  std::size_t n;
  while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) s.append(buf, n);
  bool bad = std::ferror(f) != 0;
  std::fclose(f);
  if (bad) throw std::runtime_error("cannot read " + u8s(p));
  return s;
}

std::string read_file(const fs::path& p) {
  std::string s = read_bytes(p);
  if (s.compare(0, 3, "\xEF\xBB\xBF") == 0) s.erase(0, 3);
  return s;
}

void write_atomic(const fs::path& p, const std::string& data) {
  fs::path part = p;
  part += ".part";
  std::FILE* f = os::open_write(part);
  bool ok = f && std::fwrite(data.data(), 1, data.size(), f) == data.size() && os::flush_to_disk(f);
  std::error_code ec = ok ? std::error_code() : os::last_error();
  if (f && std::fclose(f) != 0 && ok) {
    ok = false;
    ec = os::last_error();
  }
  int wait = FILE_WAIT_MS;
  if (ok) ec = os::move_file(part, p, true, wait);
  if (ok && !ec) return;
  std::error_code ec2;
  fs::remove(part, ec2);
  throw std::runtime_error("cannot write " + u8s(p) + ": " + ec.message());
}

void warn(const std::string& msg) {
  std::printf("[WARN] %s\n", msg.c_str());
  std::fflush(stdout);
}

const Json* Json::get(std::string_view key) const {
  if (kind != Obj) return nullptr;
  for (const auto& kv : o)
    if (kv.first == key) return &kv.second;
  return nullptr;
}

std::string Json::str(std::string_view key) const {
  const Json* v = get(key);
  return v && v->kind == Str ? v->s : std::string();
}

namespace {

struct JsonParser {
  std::string_view t;
  std::size_t i = 0;
  int depth = 0;

  void ws() {
    while (i < t.size() && (t[i] == ' ' || t[i] == '\t' || t[i] == '\r' || t[i] == '\n')) i++;
  }

  bool hex4(std::uint32_t& v) {
    if (i + 4 > t.size()) return false;
    v = 0;
    for (int k = 0; k < 4; k++) {
      char c = t[i++];
      v <<= 4;
      if (c >= '0' && c <= '9') v |= std::uint32_t(c - '0');
      else if (c >= 'a' && c <= 'f') v |= std::uint32_t(c - 'a' + 10);
      else if (c >= 'A' && c <= 'F') v |= std::uint32_t(c - 'A' + 10);
      else return false;
    }
    return true;
  }

  bool str(std::string& s) {
    if (i >= t.size() || t[i] != '"') return false;
    i++;
    while (i < t.size()) {
      char c = t[i++];
      if (c == '"') return true;
      if ((unsigned char)c < 0x20) return false;
      if (c != '\\') {
        s += c;
        continue;
      }
      if (i >= t.size()) return false;
      char e = t[i++];
      switch (e) {
        case '"': s += '"'; break;
        case '\\': s += '\\'; break;
        case '/': s += '/'; break;
        case 'b': s += '\b'; break;
        case 'f': s += '\f'; break;
        case 'n': s += '\n'; break;
        case 'r': s += '\r'; break;
        case 't': s += '\t'; break;
        case 'u': {
          std::uint32_t cp;
          if (!hex4(cp)) return false;
          if (cp >= 0xD800 && cp <= 0xDBFF && i + 6 <= t.size() && t[i] == '\\' && t[i + 1] == 'u') {
            std::size_t save = i;
            i += 2;
            std::uint32_t lo;
            if (hex4(lo) && lo >= 0xDC00 && lo <= 0xDFFF) cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
            else i = save;
          }
          put_utf8(s, cp);
          break;
        }
        default: return false;
      }
    }
    return false;
  }

  bool value(Json& v) {
    if (++depth > 64) return false;
    ws();
    if (i >= t.size()) return false;
    char c = t[i];
    bool ok = true;
    if (c == '{') {
      v.kind = Json::Obj;
      i++;
      ws();
      if (i < t.size() && t[i] == '}') {
        i++;
      } else {
        for (;;) {
          ws();
          std::string k;
          Json child;
          if (!str(k)) { ok = false; break; }
          ws();
          if (i >= t.size() || t[i] != ':') { ok = false; break; }
          i++;
          if (!value(child)) { ok = false; break; }
          v.o.emplace_back(std::move(k), std::move(child));
          ws();
          if (i < t.size() && t[i] == ',') { i++; continue; }
          if (i < t.size() && t[i] == '}') { i++; break; }
          ok = false;
          break;
        }
      }
    } else if (c == '[') {
      v.kind = Json::Arr;
      i++;
      ws();
      if (i < t.size() && t[i] == ']') {
        i++;
      } else {
        for (;;) {
          Json child;
          if (!value(child)) { ok = false; break; }
          v.a.push_back(std::move(child));
          ws();
          if (i < t.size() && t[i] == ',') { i++; continue; }
          if (i < t.size() && t[i] == ']') { i++; break; }
          ok = false;
          break;
        }
      }
    } else if (c == '"') {
      v.kind = Json::Str;
      ok = str(v.s);
    } else if (t.compare(i, 4, "true") == 0) {
      v.kind = Json::Bool;
      i += 4;
    } else if (t.compare(i, 5, "false") == 0) {
      v.kind = Json::Bool;
      i += 5;
    } else if (t.compare(i, 4, "null") == 0) {
      i += 4;
    } else {
      std::size_t b = i;
      while (i < t.size() && (std::strchr("0123456789+-.eE", t[i]) != nullptr)) i++;
      v.kind = Json::Num;
      ok = i > b && parse_double(t.substr(b, i - b), v.n);
    }
    depth--;
    return ok;
  }
};

}

bool json_parse(std::string_view text, Json& out) {
  JsonParser p{text};
  out = Json();
  if (!p.value(out)) return false;
  p.ws();
  return p.i == text.size();
}

void json_str(std::string& out, std::string_view s) {
  static const char* hex = "0123456789abcdef";
  out += '"';
  for (std::size_t i = 0; i < s.size(); i++) {
    unsigned char c = (unsigned char)s[i];
    if (c == '"' || c == '\\') {
      out += '\\';
      out += char(c);
    } else if (c == '\n') {
      out += "\\n";
    } else if (c == '\r') {
      out += "\\r";
    } else if (c == '\t') {
      out += "\\t";
    } else if (c < 0x20 || c == '<' || c == '>' || c == '&') {
      out += "\\u00";
      out += hex[c >> 4];
      out += hex[c & 0xF];
    } else if (c == 0xE2 && i + 2 < s.size() && (unsigned char)s[i + 1] == 0x80 &&
               ((unsigned char)s[i + 2] == 0xA8 || (unsigned char)s[i + 2] == 0xA9)) {
      out += (unsigned char)s[i + 2] == 0xA8 ? "\\u2028" : "\\u2029";
      i += 2;
    } else {
      out += char(c);
    }
  }
  out += '"';
}
