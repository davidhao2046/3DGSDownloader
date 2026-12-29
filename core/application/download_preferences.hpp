#pragma once
#include "core/domain/plan.hpp"
#include <algorithm>
#include <array>
#include <map>
#include <span>

namespace gsdl {
// New-download defaults belong to the workspace, not to a plan's edit history.
// Keys describe a source resource's purpose, never an individual share/file ID.
inline constexpr std::array<std::string_view,5> selection_preference_keys{
    "primaryModel", "cameraData", "voxelArchive", "effectVideo1", "effectVideo2"};
inline constexpr std::array<std::string_view,10> remy_selection_preference_keys{
    "primaryModel", "cameraData", "initialView", "splatModel", "audio", "cover",
    "displayVideo", "localVideo", "pointCloud", "transforms"};
using PreferenceKeys = std::span<const std::string_view>;
inline PreferenceKeys preference_keys_for(std::string_view provider) {
    if(provider=="insta360")return selection_preference_keys;
    if(provider=="remy3d")return remy_selection_preference_keys;
    return {};
}
struct SelectionPreferences {
    bool remembered{};
    std::map<std::string,bool,std::less<>> choices;
    bool operator==(const SelectionPreferences&) const = default;
};
inline bool valid_selection_preference_key(std::string_view key,PreferenceKeys keys) {
    return std::find(keys.begin(),keys.end(),key)!=keys.end();
}
inline bool recommended_selection(std::string_view key) {
    return key=="primaryModel" || key=="cameraData" || key=="initialView";
}
inline std::string_view resource_preference_key(const Resource &resource) {
    // displayName is the immutable basename received from the source adapter.
    // outputName is user editable and must not influence cross-task defaults.
    auto name=resource.displayName, format=resource.format;
    const auto lower=[](wchar_t c){return c>=L'A' && c<=L'Z'?wchar_t(c+32):c;};
    std::transform(name.begin(),name.end(),name.begin(),lower);
    std::transform(format.begin(),format.end(),format.begin(),lower);
    // The public source prefixes names with an export ordinal. Ignore it, but
    // only recognize the observed semantic basename and matching media format.
    std::size_t prefix{};
    while(prefix<name.size() && name[prefix]>=L'0' && name[prefix]<=L'9')++prefix;
    if(prefix && prefix<name.size() && name[prefix]==L'_')name.erase(0,prefix+1);
    if(format==L"sog" && (name==L"3dgs.sog" || name==L"model.sog"))return "primaryModel";
    if(format==L"json" && name==L"cameras.json")return "cameraData";
    if(format==L"zip" && name==L"3dgs.voxel.zip")return "voxelArchive";
    if(format==L"mp4" && name==L"effect_1.mp4")return "effectVideo1";
    if(format==L"mp4" && name==L"effect_2.mp4")return "effectVideo2";
    if(format==L"json" && name==L"3dgs.json")return "initialView";
    if(format==L"splat" && name==L"3dgs.splat")return "splatModel";
    if(format==L"mp3" && name==L"audio.mp3")return "audio";
    if(format==L"jpg" && name==L"cover.jpg")return "cover";
    if(format==L"mp4" && name==L"display_video.mp4")return "displayVideo";
    if(format==L"mp4" && name==L"3dgs.mp4")return "localVideo";
    if(format==L"ply" && name==L"pcd.ply")return "pointCloud";
    if(format==L"json" && name==L"transforms.json")return "transforms";
    return {};
}
// A source can expose multiple model variants. Only the first one represents
// the primary model. Later variants must not change that choice on confirmation.
inline std::string_view selection_key(const Resource &resource,PreferenceKeys keys,bool &hasPrimary) {
    const auto key=resource_preference_key(resource);
    if(!valid_selection_preference_key(key,keys))return {};
    if(key=="primaryModel") {
        if(hasPrimary)return {};
        hasPrimary=true;
    }
    return key;
}
inline void apply_selection_preferences(std::vector<Resource> &resources,const SelectionPreferences &preferences,
                                        std::string_view provider="insta360") {
    const auto keys=preference_keys_for(provider);
    bool hasPrimary{};
    for(auto &resource:resources) {
        const auto key=selection_key(resource,keys,hasPrimary);
        const auto choice=preferences.choices.find(key);
        resource.included=!key.empty() &&
            (preferences.remembered && choice!=preferences.choices.end()?choice->second:recommended_selection(key));
    }
}
inline void remember_selection_preferences(SelectionPreferences &preferences,const std::vector<Resource> &resources,
                                           std::string_view provider="insta360") {
    const auto keys=preference_keys_for(provider);
    bool hasPrimary{};
    // Missing categories do not erase previous choices. If a source returns
    // several files for one category, only remember it checked when all are
    // checked; a partial selection must never silently expand future downloads.
    std::map<std::string,bool,std::less<>> visible;
    for(const auto &resource:resources) {
        const auto key=selection_key(resource,keys,hasPrimary);
        if(key.empty())continue;
        const auto [it,inserted]=visible.emplace(key,resource.included);
        if(!inserted)it->second=it->second && resource.included;
    }
    if(visible.empty())return;
    if(!preferences.remembered) {
        preferences.choices.clear();
        for(const auto key:keys)preferences.choices.emplace(key,recommended_selection(key));
    }
    for(const auto &[key,included]:visible)preferences.choices[key]=included;
    preferences.remembered=true;
}
} // namespace gsdl
