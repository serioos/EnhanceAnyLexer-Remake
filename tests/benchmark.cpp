#include "config.hpp"
#include "fast_scanner.hpp"
#include "mock_editor.hpp"
#include "plugin_engine.hpp"
#include "style_mask.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <regex>
#include <string>
#include <vector>

using Clock = std::chrono::steady_clock;

int main() {
    // Generate a realistic 120-line visible viewport (~8.4 KB of Python code)
    std::string viewport;
    for (int i = 0; i < 60; ++i) {
        viewport += "    def compute_metric_" + std::to_string(i) +
                    "(self, cls_ref, items):  # TODO: optimize self.cache\n"
                    "        if self.enabled and cls is not None: return len(items)\n";
    }

    eal::RegexRule word_rule;
    word_rule.pattern = "\\b(self|cls|None|TODO|FIXME|NOTE)\\b";
    eal::classify_rule(word_rule);

    constexpr int kIters = 2000;

    // 1. FastScanner (WordList direct-memory flat hash table) vs std::regex
    std::vector<eal::MatchSpan> matches;
    matches.reserve(512);
    auto t0 = Clock::now();
    std::size_t fast_total = 0;
    for (int i = 0; i < kIters; ++i) {
        matches.clear();
        eal::scan_word_list(viewport, word_rule, matches);
        fast_total += matches.size();
    }
    auto t1 = Clock::now();
    const double fast_us = std::chrono::duration<double, std::micro>(t1 - t0).count() / kIters;

    const std::regex re(word_rule.pattern, std::regex_constants::ECMAScript | std::regex_constants::icase);
    auto t2 = Clock::now();
    std::size_t regex_total = 0;
    for (int i = 0; i < kIters / 10; ++i) {
        auto it = std::sregex_iterator(viewport.begin(), viewport.end(), re);
        auto end = std::sregex_iterator();
        for (; it != end; ++it) ++regex_total;
    }
    auto t3 = Clock::now();
    const double regex_us = std::chrono::duration<double, std::micro>(t3 - t2).count() / (kIters / 10);

    // 2. StyleMask O(1) vs linear vector scan (20 excluded styles)
    const std::vector<int> excluded_vec = {1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,20,21,22,23};
    eal::StyleMask mask;
    mask.set_all();
    for (int s : excluded_vec) mask.reset(s);

    constexpr int kLookups = 5'000'000;
    volatile int sink = 0;

    auto t4 = Clock::now();
    int acc1 = 0;
    for (int i = 0; i < kLookups; ++i) {
        acc1 += mask.test(i & 31) ? 1 : 0;
    }
    auto t5 = Clock::now();
    sink = sink + acc1;

    auto t6 = Clock::now();
    int acc2 = 0;
    for (int i = 0; i < kLookups; ++i) {
        const int s = i & 31;
        acc2 += (std::find(excluded_vec.begin(), excluded_vec.end(), s) == excluded_vec.end()) ? 1 : 0;
    }
    auto t7 = Clock::now();
    sink = sink + acc2;

    const double mask_ns = std::chrono::duration<double, std::nano>(t5 - t4).count() / kLookups;
    const double vec_ns  = std::chrono::duration<double, std::nano>(t7 - t6).count() / kLookups;

    std::printf("Viewport size: %zu bytes (%zu matches/pass)\n", viewport.size(), fast_total / kIters);
    std::printf("FastScanner (WordList): %.2f us/pass  |  std::regex: %.2f us/pass  |  Speedup: %.1fx\n",
                fast_us, regex_us, regex_us / fast_us);
    std::printf("StyleMask O(1):         %.2f ns/check |  Linear vec(20): %.2f ns/check |  Speedup: %.1fx\n",
                mask_ns, vec_ns, vec_ns / mask_ns);
    (void)regex_total;
    (void)sink;
    return 0;
}
