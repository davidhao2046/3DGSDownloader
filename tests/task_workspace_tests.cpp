#include "infra/storage/task_workspace.hpp"
#include <chrono>
#include <condition_variable>
#include <fstream>
#include <iostream>
#include <mutex>
#include <windows.h>

using namespace gsdl;
using namespace gsdl::storage;
namespace {
int checks{};
void require(bool value, const char *why) {
  ++checks;
  if (!value)
    throw std::runtime_error(why);
}
template <class F> void rejects(F action, const char *why) {
  try {
    action();
  } catch (const StorageError &) {
    ++checks;
    return;
  }
  throw std::runtime_error(why);
}
std::string contents(const std::filesystem::path &path) {
  std::ifstream stream(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(stream), {}};
}
std::string replace(std::string text, std::string_view from,
                    std::string_view to) {
  auto i = text.find(from);
  require(i != text.npos, "missing fixture substitution");
  text.replace(i, from.size(), to);
  return text;
}
struct TempDirectory {
  std::filesystem::path path;
  TempDirectory() {
    wchar_t temp[MAX_PATH]{};
    require(GetTempPathW(MAX_PATH, temp) != 0, "temp root");
    path = std::filesystem::path(temp) /
           (L"gsdl-workspace-test-" + std::to_wstring(GetCurrentProcessId()) +
            L"-" + std::to_wstring(GetTickCount64()));
    require(std::filesystem::create_directory(path), "create temp dir");
  }
  ~TempDirectory() {
    std::error_code ignored;
    std::filesystem::remove_all(path, ignored);
  }
};
WorkspaceSnapshot fixture() {
  DocumentStore store;
  auto plan = make_internal_fixture();
  plan.outputDirectory = L"D:\\下载测试\\任务一";
  plan.resources.front().outputName = L"正面模型.sog";
  require(bool(store.replaceLoaded(plan, L"D:\\下载测试\\计划.3dgsdl.json")),
          "fixture document");
  transfer::Report report;
  report.files.push_back(
      {plan.resources.front().id, L"D:\\下载测试\\任务一\\正面模型.sog", 123,
       std::string(32, 'a'), std::string(64, 'b'), std::string(32, 'a')});
  report.receiptPath = L"D:\\下载测试\\任务一\\.3dgsdl-receipts\\1.json";
  WorkspaceSnapshot s;
  s.lastDirectory = L"D:\\下载测试";
  s.recentDirectories={L"D:\\其他目录",L"D:\\下载测试"};
  s.lastUsedBaseDirectory=L"D:\\确认下载目录";
  s.selectionPreferences={true,{{"primaryModel",false},{"cameraData",true},{"voxelArchive",false},{"effectVideo1",true},{"effectVideo2",false}}};
  s.remySelectionPreferences={true,{{"primaryModel",true},{"cameraData",false},{"initialView",true},{"audio",true}}};
  s.tasks.push_back({"task-1",
                     store.snapshot(),
                     store.target(),
                     TaskState::Succeeded,
                     report,
                     {}});
  s.tasks.push_back({"task-2",
                     store.snapshot(),
                     {},
                     TaskState::Downloading,
                     {},
                     L"等待网络"});
  return s;
}
void codec() {
  auto s = fixture();
  auto encoded = encode_workspace(s);
  auto decoded = decode_workspace(encoded);
  require(decoded.lastDirectory == s.lastDirectory && decoded.tasks.size() == 2,
          "Unicode directory/tasks roundtrip");
  require(decoded.recentDirectories==s.recentDirectories,"recent directories independent roundtrip");
  require(decoded.lastUsedBaseDirectory==s.lastUsedBaseDirectory &&
          decoded.selectionPreferences==s.selectionPreferences,"confirmed directory and checked/unchecked preferences roundtrip");
  require(decoded.remySelectionPreferences==s.remySelectionPreferences,
          "Remy preferences independent roundtrip");
  auto v3=replace(encoded,"\"schemaVersion\":4","\"schemaVersion\":3");
  const auto remyBegin=v3.find(",\"remySelectionPreferences\":");
  const auto remyEnd=v3.find(",\"recentDirectories\":",remyBegin);
  v3.erase(remyBegin,remyEnd-remyBegin);
  for(std::size_t i=0;i<s.tasks.size();++i)
    v3=replace(v3,",\"skippedIds\":[]","");
  const auto legacy3=decode_workspace(v3);
  require(legacy3.selectionPreferences==s.selectionPreferences &&
          legacy3.lastUsedBaseDirectory==s.lastUsedBaseDirectory &&
          legacy3.remySelectionPreferences==SelectionPreferences{} &&
          legacy3.tasks[0].report.skippedIds.empty(),"v3 preferences belong only to Insta360");
  auto v2=replace(v3,"\"schemaVersion\":3","\"schemaVersion\":2");
  const auto preferenceBegin=v2.find(",\"lastUsedBaseDirectory\":");
  const auto preferenceEnd=v2.find(",\"recentDirectories\":",preferenceBegin);
  v2.erase(preferenceBegin,preferenceEnd-preferenceBegin);
  auto legacy2=decode_workspace(v2);
  require(legacy2.lastUsedBaseDirectory.empty() && !legacy2.selectionPreferences.remembered &&
          !legacy2.remySelectionPreferences.remembered &&
          legacy2.recentDirectories==s.recentDirectories,"v2 does not mistake last browsed directory for confirmed destination");
  auto v1=replace(v2,"\"schemaVersion\":2","\"schemaVersion\":1");
  const auto recentBegin=v1.find(",\"recentDirectories\":[");
  const auto recentEnd=v1.find(']',recentBegin);
  v1.erase(recentBegin,recentEnd+1-recentBegin);
  auto legacy=decode_workspace(v1);
  require(legacy.lastDirectory==s.lastDirectory && legacy.recentDirectories.empty(),"legacy directory migrates without recent list");
  require(legacy.lastUsedBaseDirectory.empty() && !legacy.selectionPreferences.remembered &&
          !legacy.remySelectionPreferences.remembered,"v1 gets no invented preference history");
  require(decoded.tasks[0].plan == s.tasks[0].document->plan,
          "strict plan roundtrip");
  require(decoded.tasks[0].id == "task-1" &&
              decoded.tasks[0].planPath == s.tasks[0].planPath,
          "task identity/path roundtrip");
  require(decoded.tasks[0].state == TaskState::Succeeded &&
              decoded.tasks[1].state == TaskState::Downloading,
          "saved state roundtrip");
  require(decoded.tasks[0].report.files.front().path ==
                  s.tasks[0].report.files.front().path &&
              decoded.tasks[0].report.files.front().bytes == 123 &&
              decoded.tasks[0].report.files.front().sha256 ==
                  std::string(64, 'b'),
          "receipt roundtrip");
  TaskListService restored;
  require(bool(restored.restore(std::move(decoded.tasks))), "restore list");
  require(restored.find("task-2")->state == TaskState::Cancelled,
          "active becomes interrupted after restart");
  require(!restored.locked("task-1") && !restored.locked("task-2"),
          "restored tasks do not run");
  require(restored.find("task-1")->plans.undo_count() == 0,
          "history is not persisted");
  s.tasks[0].error = L"https://asset.example/a?Signature=DO_NOT_PERSIST";
  s.tasks[0].report.warning = L"Signature=HIDDEN_SIGNATURE";
  auto sanitized = encode_workspace(s);
  require(sanitized.find("DO_NOT_PERSIST") == sanitized.npos &&
              sanitized.find("HIDDEN_SIGNATURE") == sanitized.npos,
          "signed URLs never persisted as error/warning");
  require(sanitized.find("signedUrl") == sanitized.npos &&
              sanitized.find("resolved") == sanitized.npos,
          "no source session storage");
  rejects(
      [&] {
        decode_workspace(
            replace(encoded, "\"schemaVersion\":4", "\"schemaVersion\":9"));
      },
      "future schema accepted");
  rejects(
      [&] {
        decode_workspace(
            replace(encoded, "\"tasks\":[", "\"unknown\":0,\"tasks\":["));
      },
      "unknown field accepted");
  rejects(
      [&] {
        decode_workspace(replace(encoded, "\"tasks\":[",
                                 "\"lastDirectory\":\"\",\"tasks\":["));
      },
      "duplicate field accepted");
  rejects([&] {decode_workspace(replace(encoded,"\"cameraData\":true","\"cameraData\":1"));},"numeric preference accepted");
  rejects([&] {decode_workspace(replace(encoded,"\"cameraData\":true","\"unknownData\":true"));},"unknown preference accepted");
  rejects([&] {decode_workspace(replace(encoded,"\"cameraData\":true","\"audio\":true"));},"Remy preference in Insta360 accepted");
  rejects([&] {decode_workspace(replace(encoded,"\"audio\":true","\"effectVideo1\":true"));},"Insta360 preference in Remy accepted");
  rejects([&] {decode_workspace(replace(encoded,"\"audio\":true","\"audio\":1"));},"numeric Remy preference accepted");
  rejects([&] {decode_workspace(replace(encoded,"\"skippedIds\":[]","\"skippedIds\":[\"https://bad\"]"));},"unsafe skipped ID accepted");
  rejects([&] {decode_workspace(replace(encoded,"\"skippedIds\":[]","\"skippedIds\":[\"a\",\"a\"]"));},"duplicate skipped ID accepted");
  rejects([&] {decode_workspace(replace(encoded,"\"remembered\":true","\"remembered\":false"));},"uncommitted choices accepted");
  rejects(
      [&] { decode_workspace(replace(encoded, "\"task-2\"", "\"task-1\"")); },
      "duplicate task accepted");
  rejects(
      [&] {
        decode_workspace(replace(encoded, "\"succeeded\"", "\"mystery\""));
      },
      "unknown state accepted");
  rejects(
      [&] {
        decode_workspace(replace(encoded, "\"bytes\":123", "\"bytes\":1.25"));
      },
      "fractional byte count accepted");
  rejects(
      [&] {
        decode_workspace(replace(encoded, "\"bytes\":123",
                                 "\"bytes\":18446744073709551616"));
      },
      "overflow accepted");
  rejects([&] { decode_workspace(std::string("\xff")); },
          "invalid UTF-8 accepted");
  rejects([&] { decode_workspace(encoded.substr(0, encoded.size() / 2)); },
          "truncated JSON accepted");
  rejects([&] { decode_workspace(std::string(max_workspace_bytes + 1, ' ')); },
          "oversize input accepted");
  auto invalid = s;
  invalid.tasks[0].document.reset();
  rejects([&] { encode_workspace(invalid); }, "null document accepted");
  invalid = s;
  invalid.tasks[0].report.files[0].path =
      L"https://asset.example/a?Signature=bad";
  rejects([&] { encode_workspace(invalid); }, "nonlocal report path accepted");
  invalid = s;
  invalid.tasks[0].report.files[0].sha256 = "not-a-sha256";
  rejects([&] { encode_workspace(invalid); }, "invalid hash accepted");
  invalid = s;
  invalid.tasks[0].id = "https://bad";
  rejects([&] { encode_workspace(invalid); }, "invalid ID accepted");
  invalid = s;
  invalid.tasks.resize(max_workspace_tasks + 1);
  rejects([&] { encode_workspace(invalid); }, "task bound ignored");
  invalid=s;invalid.lastUsedBaseDirectory=L"relative/path";
  rejects([&] {encode_workspace(invalid);},"invalid confirmed directory accepted");
  invalid=s;invalid.selectionPreferences.choices["https://secret"]=true;
  rejects([&] {encode_workspace(invalid);},"arbitrary preference key accepted");
  invalid=s;invalid.remySelectionPreferences.choices["voxelArchive"]=false;
  rejects([&] {encode_workspace(invalid);},"wrong provider preference key accepted");
  invalid=s;invalid.tasks[1].report.skippedIds={std::string(129,'a')};
  rejects([&] {encode_workspace(invalid);},"overlong skipped ID accepted");
  invalid=s;invalid.tasks[1].report.skippedIds.resize(4097,"id");
  rejects([&] {encode_workspace(invalid);},"excess skipped IDs accepted");
}
void selection_preferences() {
  std::vector<Resource> files{
    {"share-a-model",L"1_3DGS.sog",L"SOG",L"我的模型.sog",false,{}},
    {"share-a-camera",L"2_cameras.json",L"JSON",L"参数.json",false,{}},
    {"share-a-voxel",L"3_3DGS.voxel.zip",L"ZIP",L"体素.zip",true,{}},
    {"share-a-effect-1",L"4_effect_1.mp4",L"MP4",L"效果一.mp4",true,{}},
    {"share-a-effect-2",L"5_effect_2.mp4",L"MP4",L"效果二.mp4",true,{}},
    {"share-a-metadata",L"6_metadata.json",L"JSON",L"cameras.json",true,{}}};
  SelectionPreferences preferences;
  apply_selection_preferences(files,preferences);
  require(files[0].included && files[1].included,"recommended model and camera selected");
  require(!files[2].included && !files[3].included && !files[4].included && !files[5].included,
          "optional/unknown resources not automatically selected");
  require(!preferences.remembered && preferences.choices.empty(),"preview application must not commit preferences");
  files[0].included=false;files[3].included=true;
  remember_selection_preferences(preferences,files);
  require(preferences.remembered && !preferences.choices.at("primaryModel") &&
          preferences.choices.at("cameraData") && preferences.choices.at("effectVideo1"),"explicit check and uncheck retained");
  const auto committed=preferences;
  auto next=files;
  std::reverse(next.begin(),next.end());
  for(auto &resource:next){resource.id="share-b-"+resource.id;resource.included=false;resource.outputName=L"改名.bin";}
  apply_selection_preferences(next,preferences);
  require(next[2].included && next[4].included && !next[5].included,"new share reordered and renamed resources use semantic preferences");
  require(preferences==committed,"reading preferences cannot change memory");
  std::vector<Resource> missing{files[2]};
  missing[0].included=true;
  remember_selection_preferences(preferences,missing);
  require(preferences.choices.at("cameraData") && preferences.choices.at("effectVideo1") &&
          preferences.choices.at("voxelArchive") && !preferences.choices.at("primaryModel"),"missing categories retain their previous choices");
  std::vector<Resource> none{files[0],files[4],files[5]};
  apply_selection_preferences(none,preferences);
  require(std::none_of(none.begin(),none.end(),[](const auto &resource){return resource.included;}),"no applicable choice does not silently reselect model");
  auto renamed=files[0];renamed.displayName=L"9_CaMeRaS.JsOn";renamed.format=L"json";
  require(resource_preference_key(renamed)=="cameraData","ordinal and casing are not semantic identity");
  renamed.displayName=L"cameras.json";renamed.format=L"mp4";
  require(resource_preference_key(renamed).empty(),"mismatching format not treated as camera data");
  renamed.displayName=L"metadata.json";renamed.format=L"JSON";
  require(resource_preference_key(renamed).empty(),"ordinary json not treated as camera data");
}
void mixed_workspace(const std::filesystem::path &root) {
  auto insta = make_empty_plan();
  auto remy = make_empty_plan();
  require(bool(canonical_share_url(L"https://app.insta360.com/3dspace/detail/GS3Dexample",
                                   insta.source)), "synthetic Insta360 share");
  const auto share = std::wstring(L"https://www.remy3d.cn/share/"
      L"eyJzZXJpYWxpemUiOiIwMTIzNDU2Nzg5YWJjZGVmMDEyMzQ1Njc4OWFiY2RlZiIs"
      L"InNoYXJlTG9jYWwiOnRydWUsInNoYXJlQXVkaW8iOnRydWV9.") + std::wstring(64,L'a');
  require(bool(canonical_share_url(share,remy.source)), "synthetic Remy share");
  insta.resources={{"i-model",L"1_3DGS.sog",L"SOG",L"1_3DGS.sog",false,{}},
                   {"i-camera",L"2_cameras.json",L"JSON",L"2_cameras.json",true,{}}};
  auto &files=remy.resources;
  files={{"r-model",L"3DGS.sog",L"SOG",L"模型.sog",false,{}},
         {"r-camera",L"cameras.json",L"JSON",L"相机.json",false,{}},
         {"r-view",L"3DGS.json",L"json",L"起点.json",false,{}},
         {"r-splat",L"3DGS.splat",L"SPLAT",L"模型.splat",true,{}},
         {"r-audio",L"audio.mp3",L"MP3",L"音频.mp3",true,{}},
         {"r-cover",L"cover.jpg",L"JPG",L"封面.jpg",true,{}},
         {"r-preview",L"display_video.mp4",L"MP4",L"展示.mp4",true,{}},
         {"r-video",L"3DGS.mp4",L"MP4",L"视频.mp4",true,{}},
         {"r-cloud",L"pcd.ply",L"PLY",L"点云.ply",true,{}},
         {"r-transform",L"transforms.json",L"JSON",L"变换.json",true,{}},
         {"r-other",L"model.sog",L"SOG",L"其他.sog",true,{}}};
  WorkspaceSnapshot s;
  remember_selection_preferences(s.selectionPreferences,insta.resources,insta.source.provider);
  apply_selection_preferences(files,s.remySelectionPreferences,remy.source.provider);
  require(files[0].included && files[1].included && files[2].included &&
          std::none_of(files.begin()+3,files.end(),[](const auto &r){return r.included;}),
          "Remy defaults select only primary SOG, cameras and initial view");
  files[1].included=false;
  files[2].included=false;
  for(std::size_t i=3;i<10;++i)files[i].included=i!=7;
  remember_selection_preferences(s.remySelectionPreferences,files,remy.source.provider);
  const auto &prefs=s.remySelectionPreferences.choices;
  require(prefs.at("primaryModel") && !prefs.at("cameraData") && !prefs.at("initialView") &&
          prefs.at("splatModel") && prefs.at("audio") && prefs.at("cover") &&
          prefs.at("displayVideo") && !prefs.at("localVideo") &&
          prefs.at("pointCloud") && prefs.at("transforms"), "Remy optional categories independent");
  const auto confirmed=s.remySelectionPreferences;
  remember_selection_preferences(s.remySelectionPreferences,{files[0]},remy.source.provider);
  require(s.remySelectionPreferences==confirmed,"absent Remy categories do not erase choices");
  DocumentStore first,second;
  require(bool(first.replaceLoaded(insta,{})) && bool(second.replaceLoaded(remy,{})),
          "mixed plans accepted");
  transfer::Report report;
  report.skippedIds={"r-audio","r-cover"};
  s.tasks.push_back({"insta",first.snapshot(),{},TaskState::Ready,{},{}});
  s.tasks.push_back({"remy",second.snapshot(),{},TaskState::Succeeded,report,{}});
  const auto path=root/L"mixed.json";
  save_workspace_atomic(path,s);
  require(contents(path).find("eyJzZXJpYWxpemUi")==std::string::npos,
          "Remy token is not stored in plaintext");
  auto loaded=read_workspace(path);
  require(loaded && loaded->tasks.size()==2 && loaded->tasks[0].plan==insta &&
          loaded->tasks[1].plan==remy,"mixed plans survive disk reopen");
  auto next=files;
  for(auto &row:next)row.included=!row.included;
  apply_selection_preferences(next,loaded->remySelectionPreferences,remy.source.provider);
  require(next==files,"Remy check and uncheck choices restored after restart");
  auto nextInsta=insta.resources;
  nextInsta[0].included=true;
  nextInsta[1].included=false;
  apply_selection_preferences(nextInsta,loaded->selectionPreferences,insta.source.provider);
  require(nextInsta==insta.resources,"Remy confirmation leaves Insta360 choices untouched");
  TaskListService restored;
  require(bool(restored.restore(std::move(loaded->tasks))) &&
          restored.find("insta") && restored.find("remy") &&
          restored.find("remy")->report.skippedIds==report.skippedIds && !restored.busy(),
          "mixed task restore retains skipped resources without starting network work");
}
void atomic(const std::filesystem::path &root) {
  const auto path = root / L"自动保存" / L"任务列表.json";
  require(!read_workspace(path), "first launch should be missing");
  auto before = fixture();
  save_workspace_atomic(path, before);
  const auto original = contents(path);
  auto after = before;
  after.lastDirectory = L"E:\\新目录";
  after.lastUsedBaseDirectory=L"E:\\新确认目录";
  after.selectionPreferences.choices["cameraData"]=false;
  after.remySelectionPreferences.choices["initialView"]=false;
  for (auto fault : {SaveFault::before_write, SaveFault::after_write,
                     SaveFault::before_publish}) {
    rejects([&] { save_workspace_atomic(path, after, fault); },
            "injected save should fail");
    require(contents(path) == original, "failed save replaced original");
    std::size_t count{};
    for (const auto &unused :
         std::filesystem::directory_iterator(path.parent_path())) {
      (void)unused;
      ++count;
    }
    require(count == 1, "failed save leaked temporary");
  }
  save_workspace_atomic(path, after);
  require(read_workspace(path)->lastDirectory == after.lastDirectory,
          "successful replacement missing");
  const auto reopened=read_workspace(path);
  require(reopened && reopened->lastUsedBaseDirectory==after.lastUsedBaseDirectory &&
          reopened->selectionPreferences==after.selectionPreferences &&
          reopened->remySelectionPreferences==after.remySelectionPreferences,"confirmed preferences survive disk reopen");
  require(before.lastDirectory != after.lastDirectory,
          "snapshot fixture mutated");
  rejects([&] { save_workspace_atomic(path.parent_path(), after); },
          "directory target accepted");
  require(read_workspace(path)->lastDirectory == after.lastDirectory,
          "invalid target damaged workspace");
  // Untrusted persisted data does not cause any referenced media I/O.
  require(!std::filesystem::exists(root / L"正面模型.sog"),
          "workspace write created media");
}
void worker(const std::filesystem::path &root) {
  std::mutex mutex;
  std::condition_variable cv;
  bool stopped{};
  auto path = root / L"worker" / L"workspace.json";
  WorkspaceWorker io({},
                     [&] {
                       std::lock_guard lock(mutex);
                       stopped = true;
                       cv.notify_all();
                     },
                     {8, 20});
  auto s = fixture();
  require(io.submit(WorkspaceSave{11, path, s}), "save first rejected");
  s.lastDirectory = L"E:\\最后目录";
  require(io.submit(WorkspaceSave{12, path, s}), "save second rejected");
  require(io.submit(WorkspaceRead{13, path}), "read rejected");
  require(io.submit(WorkspaceSave{14, path, s, SaveFault::before_publish}),
          "failure request rejected");
  io.request_stop();
  require(!io.submit(WorkspaceRead{15, path}), "stop accepted new read");
  {
    std::unique_lock lock(mutex);
    require(cv.wait_for(lock, std::chrono::seconds(5), [&] { return stopped; }),
            "workspace worker stop timeout");
  }
  auto results = io.take_results();
  require(io.stopped() && results.size() == 4, "drain lost accepted requests");
  require(results[0].generation == 11 && results[1].generation == 12 &&
              results[2].requestId == 13 && results[3].generation == 14,
          "generations/FIFO order lost");
  require(results[0].success() && results[1].success() &&
              results[2].success() && !results[3].success(),
          "worker results wrong");
  require(results[2].data->lastDirectory == s.lastDirectory &&
              read_workspace(path)->lastDirectory == s.lastDirectory,
          "older save overwrote latest snapshot");
  bool detachedStopped{};
  {
    WorkspaceWorker detached({},
                             [&] {
                               std::lock_guard lock(mutex);
                               detachedStopped = true;
                               cv.notify_all();
                             },
                             {1, 100});
    require(detached.submit(WorkspaceRead{1, path}), "detached read rejected");
    require(!detached.submit(WorkspaceRead{2, path}), "queue bound ignored");
  }
  {
    std::unique_lock lock(mutex);
    require(cv.wait_for(lock, std::chrono::seconds(5),
                        [&] { return detachedStopped; }),
            "destructor failed to drain asynchronously");
  }
}
} // namespace
int main() {
  try {
    TempDirectory temp;
    selection_preferences();
    codec();
    mixed_workspace(temp.path);
    atomic(temp.path);
    worker(temp.path);
    std::cout << "workspace strict_codec atomic_preservation fifo_generation "
                 "async_drain passed; checks="
              << checks << '\n';
    return 0;
  } catch (const StorageError &e) {
    std::wcerr << e.detail().message << '\n';
    return 1;
  } catch (const std::exception &e) {
    std::cerr << e.what() << '\n';
    return 1;
  }
}
