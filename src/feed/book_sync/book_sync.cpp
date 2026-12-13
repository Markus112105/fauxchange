#include "feed/book_sync/book_sync.hpp"

#include "feed/not_implemented.hpp"

// OWNER-WRITTEN. Every body below is a placeholder that fails loudly. Do not fill them in
// unless the project owner asks for exactly that; see CLAUDE.md.

namespace fauxchange::feed {

DiffOutcome BookSync::on_diff(const DepthDiff&) {
  throw NotImplemented("BookSync::on_diff");
}

SnapshotOutcome BookSync::on_snapshot(const DepthSnapshot&) {
  throw NotImplemented("BookSync::on_snapshot");
}

void BookSync::reset() {
  throw NotImplemented("BookSync::reset");
}

bool BookSync::erase_level(BookSide, Price) {
  throw NotImplemented("BookSync::erase_level");
}

bool BookSync::synced() const {
  throw NotImplemented("BookSync::synced");
}

bool BookSync::wants_snapshot() const {
  throw NotImplemented("BookSync::wants_snapshot");
}

std::uint64_t BookSync::update_id() const {
  throw NotImplemented("BookSync::update_id");
}

std::optional<BookLevel> BookSync::best_bid() const {
  throw NotImplemented("BookSync::best_bid");
}

std::optional<BookLevel> BookSync::best_ask() const {
  throw NotImplemented("BookSync::best_ask");
}

std::size_t BookSync::level_count(BookSide) const {
  throw NotImplemented("BookSync::level_count");
}

BookView BookSync::view(std::size_t) const {
  throw NotImplemented("BookSync::view");
}

BookView BookSync::view() const {
  throw NotImplemented("BookSync::view");
}

}  // namespace fauxchange::feed
