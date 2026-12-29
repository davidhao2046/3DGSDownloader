#include "resolver.hpp"
#include "insta360.hpp"
#include "remy3d.hpp"
#include <charconv>
#include <chrono>

namespace gsdl::sources {
namespace {
template <class F> void retry(F f, const net::Check &check) {
  for (unsigned attempt = 0;; ++attempt) {
    check();
    try {
      f();
      return;
    } catch (const net::Error &e) {
      check();
      if (!e.retryable || attempt >= 2)
        throw;
      net::backoff(attempt, check);
    }
  }
}
std::optional<std::uint64_t> total(const net::Headers &h) {
  if (h.status == 200)
    return h.length;
  net::require_ok(h, 206);
  auto text = net::utf8(h.range);
  constexpr std::string_view prefix = "bytes 0-0/";
  if (!text.starts_with(prefix))
    throw net::Error(L"资源探测返回了不匹配的字节范围");
  auto number = std::string_view(text).substr(prefix.size());
  if (number == "*")
    return {};
  std::uint64_t n{};
  auto r = std::from_chars(number.data(), number.data() + number.size(), n);
  if (r.ec != std::errc{} || r.ptr != number.data() + number.size() || n == 0)
    throw net::Error(L"资源探测返回了无效总长度");
  return n;
}
} // namespace
ResolvedSource resolve(Snapshot request, net::Http &http,
                       const net::Check &originalCheck) {
  const auto started = std::chrono::steady_clock::now();
  const net::Check check = [&] {
    originalCheck();
    if (std::chrono::steady_clock::now() - started > std::chrono::seconds(90))
      throw net::Error(L"解析超过时间上限，请稍后重试");
  };
  if (!request || request->plan.internalFixture ||
      request->plan.source.shareUrl.empty())
    throw net::Error(L"请先提交有效的公开分享链接");
  if (auto r = validate_plan(request->plan); !r)
    throw net::Error(r.error);
  const auto &source = request->plan.source;
  const bool remy = source.provider == "remy3d";
  const auto pageRoute = remy ? net::Route::remy_page : net::Route::page;
  const auto assetRoute = remy ? net::Route::remy_asset : net::Route::asset;
  for (unsigned refresh = 0;; ++refresh) {
    try {
      std::string html;
      retry(
          [&] {
            html.clear();
            http.get(
                source.shareUrl, pageRoute, false,
                [&](const net::Headers &h) {
                  net::require_ok(h);
                  if (h.length && *h.length > 8 * 1024 * 1024)
                    throw net::Error(L"公开页面超过 8 MiB 限制");
                  return true;
                },
                [&](auto bytes) {
                  if (html.size() + bytes.size() > 8 * 1024 * 1024)
                    throw net::Error(L"公开页面超过 8 MiB 限制");
                  html += bytes;
                },
                check);
          },
          check);
      auto candidates = remy ? parse_remy3d(html, source)
                             : parse_insta360(html, source.captureId);
      ResolvedSource result{request, {}, {}};
      for (auto &r : candidates) {
        check();
        bool missing{};
        retry(
            [&] {
              http.get(
                  r.signedUrl, assetRoute, true,
                  [&](const net::Headers &h) {
                    missing = remy && (h.status == 404 || h.status == 410);
                    if (!missing)
                      r.descriptor.expectedBytes = total(h);
                    return false;
                  },
                  [](auto) {}, check);
            },
            check);
        if (missing)
          result.skipped.push_back(r.descriptor.displayName);
        else
          result.resources.push_back(std::move(r));
      }
      if (result.resources.empty())
        throw net::Error(L"此分享没有可用的原文件，请确认分享仍有效");
      return result;
    } catch (const net::Error &e) {
      check();
      if (refresh == 0 && (e.status == 401 || e.status == 403))
        continue;
      throw;
    }
  }
}
} // namespace gsdl::sources
