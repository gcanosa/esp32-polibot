#include "history_list.h"
#include <algorithm>
#include <cctype>
#include "record_file.h"

namespace {

bool contains(const char* text, const std::string& query) {
    const char* end = text + strlen(text);
    return std::search(text, end, query.begin(), query.end(), [](unsigned char a, unsigned char b) {
        return std::tolower(a) == std::tolower(b);
    }) != end;
}

} // namespace

void HistoryList::add(const std::string& network, char kind, const std::string& text, const Clock& now, size_t max_entries) {
    HistoryRecord r = {};
    r.when = now.epoch;
    r.kind = kind;
    record::set(r.network, network);
    record::set(r.text, text);
    std::lock_guard<std::mutex> lock(mutex_);
    r.id = ++id_;
    records_.push_back(r);
    // ponytail: shifting the whole list is cheap at 400 records; a ring buffer if it ever holds more
    if (records_.size() > max_entries) records_.erase(records_.begin(), records_.end() - std::max<size_t>(max_entries, 1));
    changed_ = true;
}

PsramVector<HistoryRecord> HistoryList::search(const std::string& query, uint32_t before, size_t limit, bool& more) {
    std::lock_guard<std::mutex> lock(mutex_);
    PsramVector<HistoryRecord> found;
    more = false;
    for (auto it = records_.rbegin(); it != records_.rend(); ++it) {
        if (before && it->id >= before) continue;
        if (!query.empty() && !contains(it->text, query) && !contains(it->network, query)) continue;
        if (found.size() >= limit) {
            more = true;
            break;
        }
        found.push_back(*it);
    }
    return found;
}

void HistoryList::clear() {
    std::lock_guard<std::mutex> lock(mutex_);
    changed_ = changed_ || !records_.empty();
    records_.clear();
}

void HistoryList::forget_older_than(const Clock& now, int days) {
    if (!now.epoch) return;
    std::lock_guard<std::mutex> lock(mutex_);
    const int64_t oldest = now.epoch - (int64_t)days * 86400;
    const auto gone = std::remove_if(records_.begin(), records_.end(), [&](const HistoryRecord& r) { return r.when && r.when < oldest; });
    changed_ = changed_ || gone != records_.end();
    records_.erase(gone, records_.end());
}

void HistoryList::load(const std::string& path) {
    std::lock_guard<std::mutex> lock(mutex_);
    records_.clear();
    id_ = 0;
    record::read_lines(path, [&](const std::vector<std::string>& f) {
        if (f.size() != 4 || f[1].size() != 1) return;
        HistoryRecord r = {};
        r.when = record::number(f[0]);
        r.kind = f[1][0];
        record::set(r.network, f[2]);
        record::set(r.text, f[3]);
        r.id = ++id_;
        records_.push_back(r);
    });
    changed_ = false;
}

bool HistoryList::save(const std::string& path, const Clock& now, int interval, bool force) {
    PsramVector<HistoryRecord> copy;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!changed_ || (!force && now.steady - saved_at_ < interval)) return true;
        copy = records_;
        changed_ = false;
        saved_at_ = now.steady;
    }
    const bool ok = record::write_file(path, [&](FILE* f) {
        for (const auto& r : copy) {
            if (fprintf(f, "%lld\t%c\t%s\t%s\n", (long long)r.when, r.kind, r.network, r.text) < 0) return false;
        }
        return true;
    });
    if (!ok) {
        std::lock_guard<std::mutex> lock(mutex_);
        changed_ = true;
    }
    return ok;
}
