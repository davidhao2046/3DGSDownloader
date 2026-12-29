#pragma once
#include "resolver.hpp"

namespace gsdl::sources {
std::vector<RemoteResource> parse_remy3d(std::string_view html,
                                        const Source &source);
} // namespace gsdl::sources
