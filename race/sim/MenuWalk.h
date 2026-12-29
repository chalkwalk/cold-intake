#pragma once
// Where the player is in the menu: a section, and either its rows or, above them, the sections' own names. Up and down stay in the section and
// come round by its name; left and right change what is marked: on the names, which section is open. So nothing but left and right turns a page.
#include <algorithm>
#include <vector>

namespace race {

class MenuWalk {
 public:
  static constexpr int kNames = -1;
  int page() const { return page_; }
  int row() const { return row_; }             // kNames: on the sections' names
  bool onNames() const { return row_ < 0; }
  // rows: how many each section has (at least one)
  void move(int by, const std::vector<int>& rows) {
    const int n = rows[size_t(page_)] + 1;  // (the names count as one more)
    row_ = ((row_ + 1 + by) % n + n) % n - 1;
  }
  // the next section, from wherever they are; who is on the names stays there
  void turn(int by, const std::vector<int>& rows) { open((page_ + by % int(rows.size()) + int(rows.size())) % int(rows.size()), onNames() ? kNames : 0); }
  void open(int page, int row = 0) { page_ = page; row_ = row; }
  void keepWithin(const std::vector<int>& rows) {  // (the rows may change under it)
    page_ = std::clamp(page_, 0, int(rows.size()) - 1);
    row_ = std::clamp(row_, kNames, std::max(rows[size_t(page_)] - 1, 0));
  }

 private:
  int page_ = 0, row_ = kNames;
};

}  // namespace race
