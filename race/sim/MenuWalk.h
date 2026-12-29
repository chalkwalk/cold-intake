#pragma once
// Where the player is in the menu: a section, and a row of it. Down past a section's last row goes on to the next section's first, so that
// two keys reach everything.
#include <algorithm>
#include <vector>

namespace race {

class MenuWalk {
 public:
  int page() const { return page_; }
  int row() const { return row_; }
  // rows: how many each section has (at least one)
  void move(int by, const std::vector<int>& rows) {
    for (; by > 0; --by) if (++row_ >= rows[size_t(page_)]) { page_ = (page_ + 1) % int(rows.size()); row_ = 0; }
    for (; by < 0; ++by) if (--row_ < 0) { page_ = (page_ + int(rows.size()) - 1) % int(rows.size()); row_ = rows[size_t(page_)] - 1; }
  }
  void turn(int by, const std::vector<int>& rows) { open((page_ + by % int(rows.size()) + int(rows.size())) % int(rows.size())); }
  void open(int page, int row = 0) { page_ = page; row_ = row; }
  void keepWithin(const std::vector<int>& rows) {  // (the rows may change under it)
    page_ = std::clamp(page_, 0, int(rows.size()) - 1);
    row_ = std::clamp(row_, 0, std::max(rows[size_t(page_)] - 1, 0));
  }

 private:
  int page_ = 0, row_ = 0;
};

}  // namespace race
