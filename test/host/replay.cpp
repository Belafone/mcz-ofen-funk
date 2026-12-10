// Gleichlauf-Test: Der Board-Dekoder (components/mcz_ofen/mcz_protocol.h) muss aus den
// gespeicherten Rohmitschnitten dieselben Pakete liefern wie tools/decode.py.
// Bauen+Laufen:  g++ -std=c++17 -I components/mcz_ofen test/host/replay.cpp -o /tmp/replay && /tmp/replay <eigene Mitschnitte der Mess-Firmware>.txt
#include <cstdio>
#include <fstream>
#include <regex>
#include <sstream>
#include <vector>
#include "mcz_protocol.h"
int main(int argc, char **argv) {
  for (int f = 1; f < argc; f++) {
    std::ifstream in(argv[f]); std::stringstream ss; ss << in.rdbuf(); std::string t = ss.str();
    std::regex cap(R"(=== MITSCHNITT #(\d+)[^\n]*\n([\s\S]*?)\n--- )");
    printf("== %s\n", argv[f]);
    for (auto it = std::sregex_iterator(t.begin(), t.end(), cap); it != std::sregex_iterator(); ++it) {
      std::vector<int32_t> v; std::string body = (*it)[2];
      std::regex num(R"([+-]\d+)");
      for (auto n = std::sregex_iterator(body.begin(), body.end(), num); n != std::sregex_iterator(); ++n) v.push_back(std::stol(n->str()));
      mcz::Packet p; int frames = 0;
      int hits = mcz::decodeCapture(v.data(), v.size(), p, frames);
      printf("#%2s  ", (*it)[1].str().c_str());
      if (hits) { for (int i = 0; i < 7; i++) printf("%02X ", p.b[i]); printf("  %d/%d\n", hits, frames); }
      else printf("nicht dekodierbar (%d Rahmen)\n", frames);
    }
  }
}
