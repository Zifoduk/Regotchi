#include "game/features/task_parse.hpp"

#include <cctype>
#include <cstdlib>
#include <sstream>
#include <vector>

namespace pet {

namespace {

struct Word {
  std::string raw;   // as spoken, punctuation trimmed
  std::string low;   // lower case
  bool used = false; // consumed as part of a day or time
};

const char* const kNumbers[] = {"zero",  "one",   "two",  "three", "four",   "five",  "six",
                                "seven", "eight", "nine", "ten",   "eleven", "twelve"};

int number_word(const std::string& w) {
  for (int i = 0; i <= 12; i++)
    if (w == kNumbers[i]) return i;
  return -1;
}

int minute_word(const std::string& w) {
  if (w == "fifteen") return 15;
  if (w == "thirty") return 30;
  if (w == "forty-five" || w == "fortyfive") return 45;
  if (w == "oclock" || w == "o'clock") return 0;
  return -1;
}

bool all_digits(const std::string& s) {
  if (s.empty()) return false;
  for (char c : s)
    if (!std::isdigit((unsigned char)c)) return false;
  return true;
}

// "5", "17", "5:30", "17:00", "5pm", "5:30pm", "five". Sets hour/minute and any am/pm suffix.
bool read_clock(const std::string& w, int& hour, int& minute, int& ampm) {
  std::string s = w;
  ampm = 0;
  if (s.size() > 2 && (s.compare(s.size() - 2, 2, "pm") == 0 || s.compare(s.size() - 2, 2, "am") == 0)) {
    ampm = s[s.size() - 2] == 'p' ? 2 : 1;
    s = s.substr(0, s.size() - 2);
  }
  int n = number_word(s);
  if (n > 0) {
    hour = n;
    minute = 0;
    return true;
  }
  size_t colon = s.find(':');
  std::string h = colon == std::string::npos ? s : s.substr(0, colon);
  std::string m = colon == std::string::npos ? "" : s.substr(colon + 1);
  if (!all_digits(h) || (colon != std::string::npos && (m.size() != 2 || !all_digits(m)))) return false;
  hour = std::atoi(h.c_str());
  minute = m.empty() ? 0 : std::atoi(m.c_str());
  return hour <= 23 && minute <= 59;
}

} // namespace

ParsedTask parse_task(const std::string& text) {
  std::vector<Word> words;
  std::istringstream in(text);
  std::string tok;
  while (in >> tok) {
    while (!tok.empty() && std::ispunct((unsigned char)tok.back()) && tok.back() != '\'') tok.pop_back();
    while (!tok.empty() && std::ispunct((unsigned char)tok.front())) tok.erase(0, 1);
    if (tok.empty()) continue;
    std::string low;
    for (char c : tok) low += (char)std::tolower((unsigned char)c);
    words.push_back({tok, low});
  }

  ParsedTask out;
  int hour = -1, minute = 0, ampm = 0; // ampm: 0 unknown, 1 am, 2 pm
  bool tonight = false;
  const size_t n = words.size();
  for (size_t i = 0; i < n; i++) {
    Word& w = words[i];
    if (w.low == "today") {
      out.day_offset = 0;
      w.used = true;
      continue;
    }
    if (w.low == "tonight") {
      out.day_offset = 0;
      tonight = true;
      w.used = true;
      continue;
    }
    if (w.low == "tomorrow") {
      out.day_offset = 1;
      w.used = true;
      continue;
    }
    if (w.low == "noon" || w.low == "midday") {
      hour = 12;
      minute = 0;
      ampm = 2;
      w.used = true;
      continue;
    }
    if (w.low == "midnight") {
      hour = 0;
      minute = 0;
      ampm = 1;
      w.used = true;
      continue;
    }
    if ((w.low == "am" || w.low == "pm" || w.low == "a.m" || w.low == "p.m") && hour >= 0) {
      ampm = w.low[0] == 'p' ? 2 : 1;
      w.used = true;
      continue;
    }
    // "in the morning / afternoon / evening"
    if (w.low == "in" && i + 2 < n && words[i + 1].low == "the") {
      const std::string& part = words[i + 2].low;
      if (part == "morning" || part == "afternoon" || part == "evening") {
        ampm = part == "morning" ? 1 : 2;
        w.used = words[i + 1].used = words[i + 2].used = true;
        continue;
      }
    }
    // A clock time, usually after "at": "at five", "at 5:30", "5pm", "17:00".
    bool after_at = w.low == "at" && i + 1 < n;
    Word& t = after_at ? words[i + 1] : w;
    int h, m, ap;
    if (hour < 0 && read_clock(t.low, h, m, ap) && (after_at || ap || t.low.find(':') != std::string::npos)) {
      hour = h;
      minute = m;
      if (ap) ampm = ap;
      w.used = t.used = true;
      size_t next = (after_at ? i + 1 : i) + 1;
      if (next < n && minute_word(words[next].low) >= 0) { // "five thirty", "five o'clock"
        minute = minute_word(words[next].low);
        words[next].used = true;
      }
      if (after_at) i++;
    }
  }

  if (hour >= 0) {
    if (ampm == 2 && hour < 12)
      hour += 12;
    else if (ampm == 1 && hour == 12)
      hour = 0;
    else if (ampm == 0 && (tonight ? hour < 12 : hour >= 1 && hour <= 6))
      hour += 12;
    out.minute = hour * 60 + minute;
    if (out.day_offset < 0) out.day_offset = 0;
  }

  // Drop filler at the start and dangling prepositions at the end.
  static const char* const kLeads[][3] = {{"remind", "me", "to"}, {"i", "need", "to"}, {"i", "have", "to"},
                                          {"i", "must", ""},      {"add", "", ""},     {"to", "", ""}};
  std::vector<Word*> rest;
  for (Word& w : words)
    if (!w.used) rest.push_back(&w);
  for (auto& lead : kLeads) {
    size_t len = 0;
    while (len < 3 && lead[len][0]) len++;
    bool match = rest.size() > len;
    for (size_t k = 0; match && k < len; k++) match = rest[k]->low == lead[k];
    if (match) rest.erase(rest.begin(), rest.begin() + (long)len);
  }
  while (!rest.empty() && (rest.back()->low == "at" || rest.back()->low == "on" || rest.back()->low == "by" ||
                           rest.back()->low == "for"))
    rest.pop_back();

  for (Word* w : rest) out.title += (out.title.empty() ? "" : " ") + w->raw;
  if (!out.title.empty()) out.title[0] = (char)std::toupper((unsigned char)out.title[0]);
  return out;
}

} // namespace pet
