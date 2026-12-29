#pragma once
#include "http.hpp"
#include "core/domain/bounded_json.hpp"

namespace gsdl::net::json {
using Number = bounded_json::Number;
using Value = bounded_json::Value<Error>;
using Parser = bounded_json::Parser<Error>;
} // namespace gsdl::net::json
