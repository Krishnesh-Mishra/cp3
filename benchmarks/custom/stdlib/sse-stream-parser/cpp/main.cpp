// sse-stream-parser (cpp entry) -- build 300,000 SSE events in memory, feed
// them to a streaming parser in LCG-sized chunks, hand-extract id+score from
// each `data:` payload, and fold id+score. The C++ standard library has no
// JSON parser, so (stdlib only) the payload fields are extracted with a
// small scan for the `"id":` / `"score":` integer fields; the functional
// result is identical to the stdlib-parser entries.
//
// Event N (0-indexed): "id: N\n" + "data: {payload}\n" + "\n" where
// payload = {"id":N,"v":"t{N%1000}","score":(N*37)%100000} (compact, no spaces).
// Chunk sizes: LCG32 seed 12345, a=1664525, c=1013904223, size=1+(next()%113).
// Parser: buffer string + start offset; append chunk; repeatedly find "\n\n"
// from start; extract the data: payload; h=(h*31+id+score)%1000003, count++.
// Compaction: after a chunk, if start>65536: buffer.erase(0,start), start=0
// (the std::string equivalent of buffer=buffer[start:]).
// At the end, flush any remaining non-empty event.
//
// Build:  g++ -std=c++20 -O3 -o sse-stream-parser.exe main.cpp
// Run:    sse-stream-parser.exe
//
// Expected output (two lines):
// 300000
// 150657

#include <cstdint>
#include <iostream>
#include <string>

namespace {
constexpr long long EVENTS = 300000;
constexpr long long MOD = 1000003;
constexpr std::size_t COMPACT_AT = 65536;

std::string buildText() {
  std::string out;
  out.reserve(16811450);
  for (long long n = 0; n < EVENTS; ++n) {
    const long long score = (n * 37) % 100000;
    out += "id: ";
    out += std::to_string(n);
    out += "\ndata: {\"id\":";
    out += std::to_string(n);
    out += ",\"v\":\"t";
    out += std::to_string(n % 1000);
    out += "\",\"score\":";
    out += std::to_string(score);
    out += "}\n\n";
  }
  return out;
}

// Value of the integer field whose marker (e.g. "\"id\":") starts the scan;
// digits only, matching the integer-only payload format.
long long extractInt(const std::string &payload, const std::string &marker) {
  std::size_t i = payload.find(marker) + marker.size();
  long long value = 0;
  while (i < payload.size()) {
    const char c = payload[i];
    if (c < '0' || c > '9') {
      break;
    }
    value = value * 10 + (c - '0');
    ++i;
  }
  return value;
}
} // namespace

int main() {
  const std::string text = buildText();
  const std::size_t textLen = text.size();

  long long h = 0;
  long long count = 0;
  std::string buf;
  std::size_t start = 0;
  std::size_t pos = 0;
  std::uint32_t state = 12345;

  while (pos < textLen) {
    state = state * 1664525u + 1013904223u;
    std::size_t size = 1 + (state % 113);
    if (pos + size > textLen) {
      size = textLen - pos;
    }
    buf.append(text, pos, size);
    pos += size;

    for (;;) {
      const std::size_t idx = buf.find("\n\n", start);
      if (idx == std::string::npos) {
        break;
      }
      const std::string event = buf.substr(start, idx - start);
      const std::size_t d = event.find("data: ");
      const std::string payload = event.substr(d + 6);
      const long long id = extractInt(payload, "\"id\":");
      const long long score = extractInt(payload, "\"score\":");
      h = (h * 31 + id + score) % MOD;
      ++count;
      start = idx + 2;
    }

    if (start > COMPACT_AT) {
      buf.erase(0, start);
      start = 0;
    }
  }

  if (start < buf.size()) {
    const std::string event = buf.substr(start);
    const std::size_t d = event.find("data: ");
    const std::string payload = event.substr(d + 6);
    const long long id = extractInt(payload, "\"id\":");
    const long long score = extractInt(payload, "\"score\":");
    h = (h * 31 + id + score) % MOD;
    ++count;
  }

  std::cout << count << "\n" << h << "\n";
  return 0;
}
