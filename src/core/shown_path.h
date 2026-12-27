#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace launcher {

// What to show of a path that has not enough room, the longest first: whole parts from its beginning, "…", and its last part, which
// stays whole. The last of them is that part alone, to be cut in its middle. Nothing when the text is not a path. With `after` the
// path may also come last, after " · " or two blanks; what is before it stays.
std::vector<std::string> shorterPaths(std::string_view text, bool after = false);

} // namespace launcher
