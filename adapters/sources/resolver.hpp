#pragma once
#include "core/domain/plan.hpp"
#include "infra/net/http.hpp"
#include <memory>
namespace gsdl::sources {
inline constexpr const char *insta360_version = "insta360-next-v1";
inline constexpr const char *remy3d_version = "remy3d-nuxt-v1";
inline constexpr const char *adapter_version_for(const Source &source) {
  return source.provider == "remy3d" ? remy3d_version : insta360_version;
}
struct RemoteResource {
  Resource descriptor;
  std::wstring signedUrl; // Private, process-only. Never serialize this object.
  std::string md5;
};
struct ResolvedSource {
  Snapshot request;
  std::vector<RemoteResource> resources;
  std::vector<std::wstring> skipped; // Validated basenames only, never URLs.
};
ResolvedSource resolve(Snapshot, net::Http &, const net::Check &);
} // namespace gsdl::sources
