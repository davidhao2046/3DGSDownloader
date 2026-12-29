#pragma once
#include "infra/net/http.hpp"

namespace gsdl::sources {
// Read one embedded JSON payload, without executing page scripts or following
// any of the unrelated links in the HTML.
inline std::string_view page_data(std::string_view html, std::string_view id) {
  if (html.size() > 8 * 1024 * 1024)
    throw net::Error(L"公开页面超过 8 MiB 限制");
  std::size_t p{};
  std::optional<std::string_view> found;
  while ((p = html.find("<script", p)) != html.npos) {
    auto end = html.find('>', p);
    if (end == html.npos)
      break;
    auto attrs = html.substr(p, end - p);
    auto close = html.find("</script>", end + 1);
    if (close == html.npos)
      break;
    std::size_t offset{};
    while ((offset = attrs.find("id=", offset)) != attrs.npos) {
      auto value = attrs.substr(offset + 3);
      auto delimiter = attrs[offset - 1]; // attrs starts with <script
      offset += 3;
      if (std::string_view(" \r\n\t").find(delimiter) == attrs.npos ||
          value.size() < id.size() + 2 ||
          (value.front() != '"' && value.front() != '\'') ||
          value.substr(1, id.size()) != id ||
          value[id.size() + 1] != value.front())
        continue;
      if (found)
        throw net::Error(L"公开页面有重复的来源数据");
      found = html.substr(end + 1, close - end - 1);
    }
    p = close + 9;
  }
  if (!found || found->empty())
    throw net::Error(
        L"公开页面没有可识别的资源清单；可能分享失效或页面结构改变");
  return *found;
}
} // namespace gsdl::sources
