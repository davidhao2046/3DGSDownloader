#include "remy3d.hpp"
#include "page_data.hpp"
#include "infra/net/bounded_json.hpp"
#include <charconv>

namespace gsdl::sources {
namespace {
using net::json::Value;

// Nuxt stores references into a single array. Follow only the fields needed
// for this share, never recursively expand arbitrary or cyclic page objects.
class Nuxt {
  const Value::Array &nodes_;

  const Value &lookup(const Value &index) const {
    const auto *number = std::get_if<net::json::Number>(&index.data);
    if (!number)
      throw net::Error(L"Remy3D 分享页数据引用无效");
    const auto &s = number->text;
    std::size_t i{};
    auto end = s.data() + s.size();
    auto parsed = std::from_chars(s.data(), end, i);
    if (parsed.ec != std::errc{} || parsed.ptr != end || i >= nodes_.size())
      throw net::Error(L"Remy3D 分享页数据引用超出范围");
    return nodes_[i];
  }

  const Value &reactive(const Value &wrapper) const {
    const auto &array = wrapper.array();
    if (array.size() != 2 || array[0].text() != "ShallowReactive")
      throw net::Error(L"Remy3D 分享页数据结构已改变");
    return lookup(array[1]);
  }

public:
  explicit Nuxt(const Value &root) : nodes_(root.array()) {}

  const Value &field(const Value &object, std::string_view key) const {
    return lookup(object.at(key));
  }
  const Value *optional(const Value &object, std::string_view key) const {
    const auto *fields = std::get_if<Value::Object>(&object.data);
    if (!fields)
      throw net::Error(L"Remy3D 分享页资源结构已改变");
    auto it = fields->find(key);
    // Nuxt encodes undefined as -1. A null value may also have its own slot.
    if (it == fields->end() || it->second.number("-1") ||
        std::holds_alternative<std::nullptr_t>(it->second.data))
      return nullptr;
    const auto &value = lookup(it->second);
    return std::holds_alternative<std::nullptr_t>(value.data) ? nullptr : &value;
  }
  bool flag(const Value &object, std::string_view key,
            bool absent = false) const {
    auto value = optional(object, key);
    if (!value)
      return absent;
    auto enabled = std::get_if<bool>(&value->data);
    return enabled && *enabled;
  }
  const Value &share(std::string_view token) const {
    if (nodes_.empty())
      throw net::Error(L"Remy3D 分享页未返回资源数据");
    const auto &app = reactive(nodes_.front());
    const auto &byToken = reactive(field(app, "data"));
    return field(field(byToken, "model-share-init-" + std::string(token)), "modelData");
  }
};

struct Asset {
  const char *key;
  const wchar_t *path;
  const wchar_t *format;
  bool included;
};
// Paths only constrain the URLs supplied by this share. Do not synthesize
// CDN links for missing keys, or follow links for unrelated page resources.
constexpr Asset assets[] = {
    {"sog", L"output/3DGS.sog", L"SOG", true},
    {"camera", L"output/cameras.json", L"JSON", true},
    {"json", L"output/3DGS.json", L"JSON", true},
    {"video", L"output/display_video.mp4", L"MP4", false},
    {"localVideo", L"output/3DGS.mp4", L"MP4", false},
    {"audio", L"input/audio.mp3", L"MP3", false},
    {"cover", L"input/cover.jpg", L"JPG", false},
    {"splat", L"output/3DGS.splat", L"SPLAT", false},
    {"pcd", L"input/pcd.ply", L"PLY", false},
    {"transforms", L"input/transforms.json", L"JSON", false},
};
} // namespace

std::vector<RemoteResource> parse_remy3d(std::string_view html,
                                        const Source &source) {
  bool local{}, audio{};
  if (source.provider != "remy3d" ||
      !remy_share_options(source.shareUrl, local, audio))
    throw net::Error(L"请先提交有效的 Remy3D 分享链接");
  auto token =
      net::utf8(source.shareUrl.substr(source.shareUrl.rfind(L'/') + 1));
  auto root = net::json::Parser(page_data(html, "__NUXT_DATA__")).parse();
  Nuxt nuxt(root);
  const auto &model = nuxt.share(token);
  if (!nuxt.field(model, "code").number("200"))
    throw net::Error(L"Remy3D 分享不可用，请确认链接仍可公开访问");
  const auto &data = nuxt.field(model, "data");
  const auto &info = nuxt.field(data, "modelInfo");
  if (nuxt.field(info, "serialize").text() != source.captureId)
    throw net::Error(L"Remy3D 项目编号与分享链接不匹配");
  if (!nuxt.field(info, "status").number("2"))
    throw net::Error(L"Remy3D 作品尚未就绪或状态不受支持，请稍后重试");
  local = local && nuxt.flag(data, "shareLocal", true);
  audio = audio && nuxt.flag(data, "shareAudio") &&
          nuxt.flag(info, "hasAudio", true);
  const auto &urls = nuxt.field(info, "displayUrls");
  const auto prefix = L"/" + net::wide(source.captureId) + L"/";
  std::vector<RemoteResource> result;
  for (const auto &asset : assets) {
    std::string_view key = asset.key;
    if ((key == "localVideo" && !local) || (key == "audio" && !audio))
      continue;
    const auto *value = nuxt.optional(urls, key);
    if (!value || value->text().empty())
      continue;
    auto url = net::wide(value->text());
    auto u = net::parse_url(url, net::Route::remy_asset);
    if (u.path != prefix + asset.path)
      throw net::Error(L"Remy3D 资源路径与当前分享或文件类型不匹配");
    auto name = u.path.substr(u.path.rfind(L'/') + 1);
    if (auto r = validate_output_name(name); !r)
      throw net::Error(r.error);
    auto id = "res-" + net::hash_hex(net::utf8(u.host + u.path));
    result.push_back({{id, name, asset.format, name, asset.included, {}},
                      std::move(url),
                      {}});
  }
  return result;
}
} // namespace gsdl::sources
