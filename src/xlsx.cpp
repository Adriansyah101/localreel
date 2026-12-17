#include <algorithm>
#include <cstdio>
#include <stdexcept>
#include <unordered_map>

#include "core.hpp"

namespace {

// An element with an empty name is a text node. Element names are stored without the namespace prefix.
struct XNode {
  std::string name;
  std::vector<std::pair<std::string, std::string>> attrs;
  std::vector<XNode> kids;
  std::string text;

  std::string attr(std::string_view n) const {
    for (const auto& a : attrs)
      if (a.first == n) return a.second;
    return {};
  }
  // Namespaced attributes such as r:id are matched by the local part of a prefixed name.
  std::string prefixed_attr(std::string_view local) const {
    for (const auto& a : attrs) {
      std::size_t c = a.first.find(':');
      if (c != std::string::npos && std::string_view(a.first).substr(c + 1) == local) return a.second;
    }
    return {};
  }
  const XNode* child(std::string_view n) const {
    for (const auto& k : kids)
      if (k.name == n) return &k;
    return nullptr;
  }
  void inner_text(std::string& out) const {
    if (name.empty()) out += text;
    for (const auto& k : kids) k.inner_text(out);
  }
  std::string inner_text() const {
    std::string s;
    inner_text(s);
    return s;
  }
};

std::string decode_entities(std::string_view s) {
  std::string out;
  for (std::size_t i = 0; i < s.size(); i++) {
    if (s[i] != '&') {
      out += s[i];
      continue;
    }
    std::size_t semi = s.find(';', i);
    if (semi == std::string_view::npos || semi - i > 10) {
      out += '&';
      continue;
    }
    std::string_view e = s.substr(i + 1, semi - i - 1);
    if (e == "lt") out += '<';
    else if (e == "gt") out += '>';
    else if (e == "amp") out += '&';
    else if (e == "quot") out += '"';
    else if (e == "apos") out += '\'';
    else if (!e.empty() && e[0] == '#') {
      std::uint32_t cp = 0;
      bool hexForm = e.size() > 1 && (e[1] == 'x' || e[1] == 'X');
      for (std::size_t k = hexForm ? 2 : 1; k < e.size(); k++) {
        char c = e[k];
        int d = (c >= '0' && c <= '9') ? c - '0' : (hexForm && c >= 'a' && c <= 'f') ? c - 'a' + 10
              : (hexForm && c >= 'A' && c <= 'F') ? c - 'A' + 10 : -1;
        if (d < 0 || cp > 0x10FFFF) { cp = 0xFFFD; break; }
        cp = cp * (hexForm ? 16 : 10) + std::uint32_t(d);
      }
      put_utf8(out, cp > 0x10FFFF ? 0xFFFD : cp);
    } else {
      out.append(s.substr(i, semi - i + 1));
    }
    i = semi;
  }
  return out;
}

std::string local_name(std::string_view n) {
  std::size_t c = n.find(':');
  return std::string(c == std::string_view::npos ? n : n.substr(c + 1));
}

bool all_space(std::string_view s) {
  for (char c : s)
    if (c != ' ' && c != '\t' && c != '\r' && c != '\n') return false;
  return true;
}

// Whitespace-only text is dropped except inside xml:space="preserve", matching .NET XmlDocument.
XNode parse_xml(const std::string& s) {
  XNode doc;
  std::vector<XNode*> stack{&doc};
  std::size_t i = 0;
  auto add_text = [&](std::string t) {
    XNode* top = stack.back();
    if (t.empty() || (all_space(t) && top->attr("xml:space") != "preserve")) return;
    XNode tn;
    tn.text = std::move(t);
    top->kids.push_back(std::move(tn));
  };
  while (i < s.size()) {
    if (s[i] != '<') {
      std::size_t e = s.find('<', i);
      if (e == std::string::npos) e = s.size();
      add_text(decode_entities(std::string_view(s).substr(i, e - i)));
      i = e;
      continue;
    }
    if (s.compare(i, 4, "<!--") == 0) {
      std::size_t e = s.find("-->", i);
      i = e == std::string::npos ? s.size() : e + 3;
    } else if (s.compare(i, 9, "<![CDATA[") == 0) {
      std::size_t e = s.find("]]>", i);
      if (e == std::string::npos) e = s.size();
      add_text(s.substr(i + 9, e - i - 9));
      i = e == s.size() ? e : e + 3;
    } else if (s.compare(i, 2, "<?") == 0 || s.compare(i, 2, "<!") == 0) {
      std::size_t e = s.find('>', i);
      i = e == std::string::npos ? s.size() : e + 1;
    } else if (s.compare(i, 2, "</") == 0) {
      std::size_t e = s.find('>', i);
      if (stack.size() > 1) stack.pop_back();
      i = e == std::string::npos ? s.size() : e + 1;
    } else {
      std::size_t j = i + 1;
      while (j < s.size() && s[j] != ' ' && s[j] != '\t' && s[j] != '\r' && s[j] != '\n' && s[j] != '/' && s[j] != '>') j++;
      XNode el;
      el.name = local_name(std::string_view(s).substr(i + 1, j - i - 1));
      bool selfClose = false;
      while (j < s.size()) {
        while (j < s.size() && (s[j] == ' ' || s[j] == '\t' || s[j] == '\r' || s[j] == '\n')) j++;
        if (j >= s.size()) break;
        if (s[j] == '>') { j++; break; }
        if (s[j] == '/') { selfClose = true; j++; continue; }
        std::size_t eq = s.find('=', j);
        if (eq == std::string::npos) { j = s.size(); break; }
        std::string an = s.substr(j, eq - j);
        while (!an.empty() && (an.back() == ' ' || an.back() == '\t')) an.pop_back();
        std::size_t q = eq + 1;
        while (q < s.size() && s[q] != '"' && s[q] != '\'') q++;
        if (q >= s.size()) { j = s.size(); break; }
        std::size_t qe = s.find(s[q], q + 1);
        if (qe == std::string::npos) { j = s.size(); break; }
        el.attrs.emplace_back(an, decode_entities(std::string_view(s).substr(q + 1, qe - q - 1)));
        j = qe + 1;
      }
      stack.back()->kids.push_back(std::move(el));
      if (!selfClose) stack.push_back(&stack.back()->kids.back());
      i = j;
    }
  }
  return doc;
}

XNode load_xml(const fs::path& p) {
  std::error_code ec;
  if (!fs::is_regular_file(p, ec)) return {};
  return parse_xml(read_file(p));
}

std::string zip_entry_path(std::string p) {
  for (char& c : p)
    if (c == '\\') c = '/';
  while (!p.empty() && p.front() == '/') p.erase(0, 1);
  if (p.size() >= 3 && ieq(std::string_view(p).substr(0, 3), "xl/")) return p;
  return "xl/" + p;
}

void find_all(const XNode& n, std::string_view name, std::vector<const XNode*>& out) {
  for (const auto& k : n.kids) {
    if (k.name == name) out.push_back(&k);
    find_all(k, name, out);
  }
}

const XNode* find_first(const XNode& n, std::string_view name) {
  for (const auto& k : n.kids) {
    if (k.name == name) return &k;
    if (const XNode* r = find_first(k, name)) return r;
  }
  return nullptr;
}

// Old scanner order: activeTab, first visible, first, any with an existing rels target, sheet1.xml / sheetN.xml.
fs::path resolve_sheet(const fs::path& dir) {
  auto exists = [&](const std::string& rel) {
    std::error_code ec;
    return fs::is_regular_file(dir / u8p(rel), ec);
  };
  XNode wb = load_xml(dir / "xl" / "workbook.xml");
  XNode rels = load_xml(dir / "xl" / "_rels" / "workbook.xml.rels");
  std::unordered_map<std::string, std::string> relMap;
  std::vector<const XNode*> relNodes, sheets;
  find_all(rels, "Relationship", relNodes);
  for (const XNode* r : relNodes) {
    std::string id = r->attr("Id"), target = r->attr("Target");
    if (!id.empty() && !target.empty()) relMap[id] = zip_entry_path(target);
  }
  if (const XNode* sheetsNode = find_first(wb, "sheets"))
    for (const auto& k : sheetsNode->kids)
      if (k.name == "sheet") sheets.push_back(&k);
  auto target_of = [&](const XNode* sh) -> std::string {
    std::string rid = sh->prefixed_attr("id");
    auto it = relMap.find(rid);
    return it != relMap.end() && exists(it->second) ? it->second : std::string();
  };
  if (!sheets.empty() && !relNodes.empty()) {
    const XNode* selected = nullptr;
    const XNode* bookViews = find_first(wb, "bookViews");
    const XNode* view = bookViews ? bookViews->child("workbookView") : nullptr;
    if (view) {
      std::string at = view->attr("activeTab");
      double idx;
      if (!at.empty() && parse_double(at, idx) && idx >= 0 && idx < double(sheets.size()) && idx == double(long(idx)))
        selected = sheets[std::size_t(idx)];
    }
    if (!selected)
      for (const XNode* sh : sheets) {
        std::string st = lower_ascii(sh->attr("state"));
        if (st != "hidden" && st != "veryhidden") { selected = sh; break; }
      }
    if (!selected) selected = sheets[0];
    std::string t = target_of(selected);
    if (!t.empty()) return dir / u8p(t);
    for (const XNode* sh : sheets) {
      t = target_of(sh);
      if (!t.empty()) return dir / u8p(t);
    }
  }
  if (exists("xl/worksheets/sheet1.xml")) return dir / "xl" / "worksheets" / "sheet1.xml";
  std::error_code ec;
  std::vector<fs::path> cands;
  for (const auto& e : fs::directory_iterator(dir / "xl" / "worksheets", ec)) {
    std::string n = u8s(e.path().filename());
    if (n.size() > 10 && n.compare(0, 5, "sheet") == 0 && n.compare(n.size() - 4, 4, ".xml") == 0 &&
        n.find_first_not_of("0123456789", 5) == n.size() - 4)
      cands.push_back(e.path());
  }
  std::sort(cands.begin(), cands.end());
  return cands.empty() ? fs::path() : cands.front();
}

bool parse_int(std::string_view s, long long& out) {
  while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
  while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) s.remove_suffix(1);
  bool neg = false;
  if (!s.empty() && (s.front() == '+' || s.front() == '-')) {
    neg = s.front() == '-';
    s.remove_prefix(1);
  }
  if (s.empty() || s.size() > 10) return false;
  long long v = 0;
  for (char c : s) {
    if (c < '0' || c > '9') return false;
    v = v * 10 + (c - '0');
  }
  if (neg) v = -v;
  if (v < -2147483648LL || v > 2147483647LL) return false;
  out = v;
  return true;
}

std::vector<CatalogItem> parse_catalog(const fs::path& dir) {
  std::vector<std::string> shared;
  XNode sst = load_xml(dir / "xl" / "sharedStrings.xml");
  if (const XNode* root = sst.child("sst")) {
    for (const auto& si : root->kids) {
      if (si.name != "si") continue;
      std::string text;
      for (const auto& k : si.kids) {
        if (k.name == "t") k.inner_text(text);
        else if (k.name == "r")
          for (const auto& rt : k.kids)
            if (rt.name == "t") rt.inner_text(text);
      }
      shared.push_back(std::move(text));
    }
  }
  fs::path sheetPath = resolve_sheet(dir);
  std::vector<CatalogItem> items;
  if (sheetPath.empty()) return items;
  XNode sheet = load_xml(sheetPath);
  const XNode* ws = sheet.child("worksheet");
  const XNode* data = ws ? ws->child("sheetData") : nullptr;
  if (!data) return items;
  bool header = true;
  for (const auto& row : data->kids) {
    if (row.name != "row") continue;
    if (header) {
      header = false;
      continue;
    }
    std::unordered_map<std::string, std::string> vals;
    for (const auto& c : row.kids) {
      if (c.name != "c") continue;
      std::string col;
      for (char ch : c.attr("r"))
        if (ch < '0' || ch > '9') col += ch;
      const XNode* v = c.child("v");
      std::string raw = v ? v->inner_text() : std::string();
      std::string t = c.attr("t");
      if (t == "s" && !raw.empty()) {
        long long idx;
        if (parse_int(raw, idx) && idx >= 0 && idx < (long long)shared.size()) raw = shared[std::size_t(idx)];
      }
      if (t == "inlineStr") {
        const XNode* is = c.child("is");
        raw = is ? is->inner_text() : std::string();
      }
      vals[col] = clean_inline(raw);
    }
    if (vals["C"].empty()) continue;
    std::string folder = clean_inline(vals["B"]);
    if (ieq(folder, "Total video")) continue;
    CatalogItem it;
    long long no;
    it.no = parse_int(vals["A"], no) ? no : (long long)items.size() + 1;
    it.folder = folder;
    it.title = clean_inline(vals["C"]);
    it.origTitle = clean_inline(vals["D"]);
    it.artist = clean_inline(vals["E"]);
    items.push_back(std::move(it));
  }
  return items;
}

// fs::copy_file in static libstdc++ pulls in filebuf and the whole locale machinery (+300 KB).
void copy_bytes(const fs::path& from, const fs::path& to) {
  std::FILE* in = os::open_read(from);
  std::FILE* out = in ? os::open_write(to) : nullptr;
  bool ok = in && out;
  char buf[65536];
  std::size_t n;
  while (ok && (n = std::fread(buf, 1, sizeof buf, in)) > 0) ok = std::fwrite(buf, 1, n, out) == n;
  if (in) {
    ok = ok && !std::ferror(in);
    std::fclose(in);
  }
  if (out && std::fclose(out) != 0) ok = false;
  if (!ok) throw std::runtime_error("cannot copy " + u8s(from.filename()));
}

}

// Copied into an ASCII-named temp directory so tar/unzip never receive a Unicode path.
std::vector<CatalogItem> read_xlsx_catalog(const fs::path& xlsx) {
  fs::path dir = os::temp_dir() / ("localreel-xlsx-" + os::unique_suffix());
  fs::create_directories(dir);
  std::vector<CatalogItem> items;
  try {
    copy_bytes(xlsx, dir / "book.xlsx");
    if (!os::xlsx_extract(dir)) throw std::runtime_error("cannot extract " + u8s(xlsx.filename()));
    items = parse_catalog(dir);
  } catch (...) {
    std::error_code ec;
    fs::remove_all(dir, ec);
    throw;
  }
  std::error_code ec;
  fs::remove_all(dir, ec);
  return items;
}
