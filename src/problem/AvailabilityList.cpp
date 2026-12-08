#include "problem/AvailabilityList.h"

#include <algorithm>
#include <cassert>
#include <utility>

namespace orsp {

AvailabilityList::AvailabilityList(std::vector<int> points) : points_(std::move(points)) {
    if (points_.empty()) points_.push_back(0);
    assert(std::is_sorted(points_.begin(), points_.end()));
    assert(points_.back() < kClosedTail);
    if (isClosed(points_)) points_.push_back(kClosedTail);  // never free after the last point
}

int AvailabilityList::findSlot(int earliest, int length) {
    // Lists longer than this are searched with a binary search first; short lists (the common
    // case) are cheaper to scan linearly.
    constexpr int kLinearSearchSlots = 8;
    while (true) {
        const int tail = tailIndex();
        int first = 0;  // first bounded slot that may fit
        const int boundedSlots = tail / 2;
        if (boundedSlots > kLinearSearchSlots) {
            // A bounded slot [a, b) can only fit if b >= earliest + length; slot ends are sorted.
            const int target = earliest + length;
            int lo = 0;
            int hi = boundedSlots;
            while (lo < hi) {
                const int mid = (lo + hi) / 2;
                if (points_[static_cast<std::size_t>(2 * mid + 1)] < target) lo = mid + 1;
                else hi = mid;
            }
            first = 2 * lo;
        }
        for (int i = first; i < tail; i += 2) {
            const int a = points_[static_cast<std::size_t>(i)];
            const int b = points_[static_cast<std::size_t>(i) + 1];
            if (b - (earliest > a ? earliest : a) >= length) return i;
        }
        if (pending_ == nullptr) return tail;  // the real tail
        loadMore();                            // the placeholder: look at the next slots too
    }
}

void AvailabilityList::loadOnDemand() {
    assert(pending_ == nullptr);
    if (points_.size() <= kOnDemandPoints) return;
    auto all = std::make_shared<const std::vector<int>>(std::move(points_));
    next_ = 2 * kSlotsPerLoad;
    points_.assign(all->begin(), all->begin() + static_cast<std::ptrdiff_t>(next_));
    points_.push_back((*all)[next_]);  // placeholder
    pending_ = std::move(all);
}

void AvailabilityList::loadMore() {
    const std::vector<int>& all = *pending_;
    points_.pop_back();  // the placeholder
    const std::size_t end = std::min(next_ + 2 * kSlotsPerLoad, all.size() - 1);
    points_.insert(points_.end(), all.begin() + static_cast<std::ptrdiff_t>(next_),
                   all.begin() + static_cast<std::ptrdiff_t>(end));
    next_ = end;
    points_.push_back(all[next_]);  // a new placeholder, or the real tail
    if (next_ == all.size() - 1) pending_.reset();
}

bool AvailabilityList::dropIfShort(int index, int minSlotLength) {
    const auto i = static_cast<std::size_t>(index);
    if (i + 1 >= points_.size()) return false;  // the tail is never dropped
    if (points_[i + 1] - points_[i] >= minSlotLength) return false;
    points_.erase(points_.begin() + static_cast<std::ptrdiff_t>(i),
                  points_.begin() + static_cast<std::ptrdiff_t>(i) + 2);
    return true;
}

void AvailabilityList::reserve(int index, int start, int length, int minSlotLength) {
    assert(index >= 0 && index <= tailIndex());
    assert(start >= slotStart(index));
    assert(static_cast<long long>(start) + length <= slotEnd(index));
    const auto i = static_cast<std::ptrdiff_t>(index);
    if (points_[static_cast<std::size_t>(index)] == start) {
        // The reservation starts with the slot: the slot now begins after it.
        points_[static_cast<std::size_t>(index)] += length;
        dropIfShort(index, minSlotLength);
    } else {
        // Split [a, b) into [a, start) and [start + length, b).
        points_.insert(points_.begin() + i + 1, {start, start + length});
        dropIfShort(index + 2, minSlotLength);  // the later slot first: indices before it stay valid
        dropIfShort(index, minSlotLength);
    }
}

void AvailabilityList::dropShortSlots(int minSlotLength) {
    assert(pending_ == nullptr);
    for (int i = tailIndex() - 2; i >= 0; i -= 2) dropIfShort(i, minSlotLength);
}

}  // namespace orsp
