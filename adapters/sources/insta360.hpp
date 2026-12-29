#pragma once
#include "resolver.hpp"

namespace gsdl::sources {
inline constexpr const char *adapter_version = insta360_version;
std::vector<RemoteResource> parse_insta360(std::string_view html,
                                           std::string_view captureId);
} // namespace gsdl::sources
