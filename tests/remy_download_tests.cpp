#include "core/application/plan_service.hpp"
#include "core/application/transfer_service.hpp"
#include <iostream>
#include <stdexcept>

namespace fs = std::filesystem;
using namespace gsdl;
namespace {
#define CHECK(x) do { if (!(x)) throw std::runtime_error(#x); } while (false)
struct Fake : net::Http {
  unsigned status{404};
  int calls{};
  void get(std::wstring_view url, net::Route route, bool probe,
           const net::OnHeaders &head, const net::OnBytes &body,
           const net::Check &check) override {
    CHECK(!probe && route == net::Route::remy_asset);
    ++calls;
    check();
    if (url == L"gone") head({status, {}, {}});
    else if (head({200, 4, {}})) body("data");
  }
};
const auto link = std::wstring(L"https://www.remy3d.cn/share/"
    L"eyJzZXJpYWxpemUiOiIwMTIzNDU2Nzg5YWJjZGVmMDEyMzQ1Njc4OWFiY2RlZiIs"
    L"InNoYXJlTG9jYWwiOnRydWUsInNoYXJlQXVkaW8iOnRydWV9.") + std::wstring(64, L'0');
const Resource model{"sog", L"3DGS.sog", L"SOG", L"model.sog", true, 4};
const Resource camera{"camera", L"cameras.json", L"JSON", L"cameras.json", true, 4};
const Resource view{"view", L"3DGS.json", L"JSON", L"3DGS.json", true, 4};
void run(const fs::path &dir, unsigned status, bool missingAtResolve, bool allGone) {
  PlanService plan;
  CHECK(plan.edit("source.shareUrl", {}, link));
  CHECK(plan.edit("outputDirectory", {}, dir.wstring()));
  CHECK(plan.acceptResolved(plan.snapshot(), {camera, model}, "test"));
  if (allGone) CHECK(plan.edit("resource.included", "sog", L"false"));
  auto before=plan.snapshot();
  auto changed=model;
  changed.expectedBytes=9;
  if(!allGone) CHECK(!plan.acceptResolved(before, {changed}, "test"));
  sources::ResolvedSource source{before, {{model,L"model",{}}, {view,L"new",{}}}, {}};
  if (!missingAtResolve) source.resources.push_back({camera,L"gone",{}});
  CHECK(transfer::compatible(before,source));
  std::vector<Resource> refreshed;
  if (!missingAtResolve) refreshed.push_back(camera);
  refreshed.push_back(model);
  refreshed.push_back(view);
  CHECK(plan.acceptResolved(before, refreshed, "test"));
  CHECK(plan.snapshot()->plan.resources.size()==3);
  for(const auto &r:plan.snapshot()->plan.resources)
    if(r.id=="view") CHECK(!r.included);
  Fake http;
  http.status=status;
  transfer::Report report;
  transfer::CancelGate gate;
  bool failed=false;
  try {
    transfer::download(plan.snapshot(),source,http,gate,[](const auto &){},report);
  } catch(const net::Error &e) {
    failed=true;
    if(!allGone && e.status!=status) std::cerr << net::utf8(e.message) << '\n';
    if(!allGone) CHECK(e.status==status);
  }
  CHECK(failed==(allGone || status==500));
  // A service outage gets the initial request and the normal two retries.
  CHECK(http.calls==(status==500 ? 3 : int(!missingAtResolve)+int(!failed)));
  CHECK(!fs::exists(dir/camera.outputName) && !fs::exists(dir/view.outputName));
  CHECK(fs::exists(dir/model.outputName)==!failed);
  CHECK(report.files.size()==std::size_t(!failed));
  if(status!=500) {
    CHECK(report.skippedIds==std::vector<std::string>{"camera"});
    if(!failed) CHECK(transfer::check_local(report.files.front())==transfer::LocalState::available);
  } else CHECK(report.skippedIds.empty());
  for(const auto &entry:fs::directory_iterator(dir)) CHECK(entry.path().extension()!=L".part");
}
}
int wmain(int argc, wchar_t **argv) {
  try {
    CHECK(argc==2);
    auto root=fs::path(argv[1])/make_empty_plan().planId;
    run(root/L"missing-at-probe",404,true,false);
    run(root/L"missing-after-probe",404,false,false);
    run(root/L"gone",410,false,false);
    run(root/L"none-selected-available",410,false,true);
    run(root/L"server-error",500,false,false);
    std::cout << "Remy3D selected-file checks passed\n";
    return 0;
  } catch(const std::exception &e) {
    std::cerr<<e.what()<<'\n';
    return 1;
  }
}
