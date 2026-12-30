#include "recomp_mod.h"
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#define CHECK(x) do{if(!(x)){std::fprintf(stderr,"line %d: %s (%s)\n",__LINE__,#x,rmod_error(context));return 1;}}while(0)
static rmod_context* active=nullptr;
static int activations=0;
static void plugin(){char value[16],asset[2048];if(!rmod_option_get(active,"level",value,sizeof(value))||std::strcmp(value,"5")||!rmod_asset_get(active,"assets/note.txt",asset,sizeof(asset))||rmod_asset_get(active,"../escape.txt",asset,sizeof(asset)))std::abort();++activations;}
static void other_plugin(){}
struct Engine {
    std::array<uint8_t,8> ram{{1,2,3,4,5,6,7,8}};
    std::array<uint8_t,8> cartridge{{8,7,6,5,4,3,2,1}};
    int fail_write=0,writes=0,hooks=0,commits=0,rollbacks=0;
    bool fail_restore=false;
    bool fail_hook=false;
};
static int begin(void* user){static_cast<Engine*>(user)->writes=0;return 1;}
static uint8_t* memory(Engine* e,const char* space){return !std::strcmp(space,"ram")?e->ram.data():!std::strcmp(space,"cartridge")?e->cartridge.data():nullptr;}
static int read(void* u,const char* s,uint64_t a,uint8_t* out,size_t n){auto* p=memory(static_cast<Engine*>(u),s);if(!p||a>8||n>8-a)return 0;std::memcpy(out,p+a,n);return 1;}
static int write(void* u,const char* s,uint64_t a,const uint8_t* value,size_t n){auto* e=static_cast<Engine*>(u);auto* p=memory(e,s);if(!p||a>8||n>8-a)return 0;++e->writes;if(e->fail_restore&&e->writes>2)return 0;std::memcpy(p+a,value,n);return e->writes!=e->fail_write;}
static int hook(void* u,const char*){auto* e=static_cast<Engine*>(u);++e->hooks;return !e->fail_hook;}
static void finish(void* u,int committed){auto* e=static_cast<Engine*>(u);if(committed)++e->commits;else{++e->rollbacks;e->hooks=0;}}
static void write_text(const std::filesystem::path& path,const std::string& text){std::filesystem::create_directories(path.parent_path());std::ofstream(path,std::ios::binary)<<text;}
// One package that cannot be read: the whole catalog fails without the opt-in, and only that package with it.
static int left_out(const std::filesystem::path& root,const char* hash,const std::string& data,
                    const rmod_verified_image* image){
    namespace fs=std::filesystem;const fs::path place=root/"unreadable",packages=place/"packages";const auto original=(root/"original.bin").string(),at=place.string();
    rmod_context* context=rmod_create();CHECK(context);
    const auto archive=[&](const char* name){return (root/(std::string(name)+".rmod")).string();};
    const auto prepare=[&](bool leave){rmod_destroy(context);context=rmod_create();return context&&(!leave||rmod_leave_out_unreadable(context,1))&&rmod_register_plugin(context,"conflict.plugin",nullptr,other_plugin);};
    const auto open=[&](bool leave){return prepare(leave)&&rmod_initialize(context,at.c_str(),"fixture",hash);};
    const auto find=[&](const std::string& package,const std::string& version){rmod_left_out_info one{};for(size_t i=0;rmod_left_out_at(context,i,&one);++i)if(package==one.package&&version==one.version)return one;return rmod_left_out_info{};};
    CHECK(open(true)&&!rmod_leave_out_unreadable(context,0)&&rmod_install(context,archive("conflict").c_str())&&rmod_left_out_count(context)==0);
    CHECK(rmod_enable(context,"conflict","main",1)&&rmod_commit(context,original.c_str()));std::array<uint8_t,32> alone{},after{};rmod_identity(context,alone.data());
    std::string manifest;{std::ifstream in(packages/"conflict/1/manifest.toml",std::ios::binary);manifest.assign(std::istreambuf_iterator<char>(in),{});}
    write_text(packages/"torn/1/manifest.toml","this is no manifest");
    CHECK(!open(false)&&*rmod_error(context)); // as ever
    write_text(packages/"renamed/1/manifest.toml",manifest);write_text(packages/"flat/manifest.toml",manifest);write_text(packages/"flat/assets/note.txt","unpacked by hand");
    write_text(packages/"conflict/2/note.txt","nothing else");write_text(packages/"a file.txt","no package");fs::create_directories(packages/"empty");
    CHECK(open(true)&&rmod_feature_count(context)==1&&rmod_left_out_count(context)==4);rmod_left_out_info one{};CHECK(!rmod_left_out_at(context,4,&one)&&!rmod_left_out_at(context,0,nullptr));
    for(const auto& [package,version]:std::vector<std::pair<const char*,const char*>>{{"torn","1"},{"renamed","1"},{"flat",""},{"conflict","2"}}){one=find(package,version);CHECK(one.message&&*one.message&&!one.enabled);}
    CHECK(std::strstr(find("renamed","1").message,"does not match manifest")&&std::strstr(find("flat","").message,"no manifest.toml"));
    // None of them is on, so nothing is refused, and nobody can tell the run from one without them.
    CHECK(rmod_diagnostic_count(context)==0&&rmod_commit(context,original.c_str()));rmod_identity(context,after.data());CHECK(after==alone);
    // One that was on when it broke. It is not left out in silence.
    write_text(packages/"conflict/1/manifest.toml","");CHECK(open(true)&&rmod_feature_count(context)==0&&find("conflict","1").enabled&&!find("conflict","2").enabled&&!rmod_commit(context,original.c_str()));
    CHECK(!rmod_commit_bytes(context,data.data(),data.size())&&*rmod_error(context));
    CHECK(!rmod_commit_verified(context,image)&&*rmod_error(context));
    rmod_diagnostic_info said{};CHECK(rmod_diagnostic_count(context)==1&&rmod_diagnostic_at(context,0,&said)&&!std::strcmp(said.package_id,"conflict")&&!*said.feature_id&&!std::strcmp(said.resource,"package:1")&&*said.message);
    CHECK(!rmod_left_out_disable(context,"conflict","3")&&!rmod_left_out_disable(context,nullptr,"1")&&rmod_left_out_disable(context,"conflict","1")&&!find("conflict","1").enabled&&rmod_commit(context,original.c_str()));
    CHECK(open(true)&&!find("conflict","1").enabled&&rmod_commit(context,original.c_str())); // which was saved
    // Another version that can be read: turned on, it is the one that is chosen.
    write_text(packages/"conflict/1/manifest.toml",manifest);CHECK(open(true)&&rmod_enable(context,"conflict","main",1)&&rmod_commit(context,original.c_str()));
    auto second=manifest;const auto mark=second.find("version = \"1\"");CHECK(mark!=std::string::npos);second.replace(mark,13,"version = \"2\"");
    write_text(packages/"conflict/1/manifest.toml","");write_text(packages/"conflict/2/manifest.toml",second);CHECK(open(true)&&find("conflict","1").enabled&&!rmod_commit(context,original.c_str()));
    CHECK(rmod_enable(context,"conflict","main",0)&&rmod_enable(context,"conflict","main",1)&&!find("conflict","1").enabled&&rmod_commit(context,original.c_str()));
    // Removed: its folder and nothing beside it, and what is chosen and not saved yet stays.
    CHECK(rmod_enable(context,"conflict","main",0)&&rmod_left_out_remove(context,"conflict","1")&&!fs::exists(packages/"conflict/1")&&fs::exists(packages/"conflict/2/manifest.toml"));
    rmod_feature_info feature{};CHECK(rmod_feature_at(context,0,&feature)&&!feature.enabled&&!rmod_left_out_remove(context,"conflict","1")&&!rmod_left_out_remove(context,"conflict","2"));
    CHECK(rmod_left_out_remove(context,"flat","")&&!fs::exists(packages/"flat")&&rmod_left_out_remove(context,"torn","1")&&!fs::exists(packages/"torn")&&rmod_left_out_count(context)==1);
    // A link goes, and what it leads to stays. A host that lets nobody make one has none to test.
    write_text(root/"elsewhere/1/keep.txt","kept");std::error_code none;fs::create_directory_symlink(root/"elsewhere",packages/"link",none);
    if(!none){
        CHECK(open(true)&&rmod_left_out_count(context)==2&&find("link","").message&&rmod_left_out_remove(context,"link","")&&!fs::exists(fs::symlink_status(packages/"link"))&&fs::exists(root/"elsewhere/1/keep.txt"));
        fs::create_directory_symlink(root/"elsewhere",packages/"renamed/1/inner",none);CHECK(!none&&!rmod_left_out_remove(context,"renamed","1")&&fs::exists(root/"elsewhere/1/keep.txt"));fs::remove(packages/"renamed/1/inner");
    }
    CHECK(rmod_left_out_remove(context,"renamed","1")&&rmod_left_out_count(context)==0&&open(false)&&rmod_feature_count(context)==1&&rmod_left_out_count(context)==0);
    rmod_destroy(context);return 0;
}
int main(int argc,char** argv){
    if(argc!=3)return 2;
    const std::filesystem::path root=argv[1];
    rmod_context* context=rmod_create();active=context;
    CHECK(context);
    const auto initialize=[&](rmod_context* c,const char* name){return rmod_initialize(c,(root/name).string().c_str(),"fixture",argv[2]);};
    const auto install=[&](const char* name){return rmod_install(context,(root/(std::string(name)+".rmod")).string().c_str());};
    const auto original=(root/"original.bin").string();
    std::ifstream input(original,std::ios::binary);
    const std::string data{std::istreambuf_iterator<char>(input),std::istreambuf_iterator<char>()};
    std::string_view remaining(data);
    auto reader=[](void* user,void* buffer,size_t capacity,size_t* count){
        auto& source=*static_cast<std::string_view*>(user);
        *count=std::min(capacity,source.size());
        source.copy(static_cast<char*>(buffer),*count);
        source.remove_prefix(*count);
        return 1;
    };
    std::array<uint8_t,32> digest{};
    CHECK(rmod_sha256_bytes(data.data(),data.size(),digest.data()));
    rmod_verified_image* image=nullptr;
    CHECK(rmod_verify_image(&image,data.size(),digest.data(),reader,&remaining)==1&&image&&remaining.empty());
    CHECK(initialize(context,"catalog"));
    CHECK(!rmod_commit_verified(context,nullptr)&&*rmod_error(context));
    CHECK(rmod_register_plugin(context,"base.plugin","video.renderer",plugin));
    CHECK(rmod_register_plugin(context,"conflict.plugin","video.renderer",other_plugin));
    CHECK(install("base"));CHECK(install("dependent"));CHECK(install("conflict"));
    CHECK(install("base")); // Exact reinstall is a no-op.
    const auto installed_asset=root/"catalog/packages/base/1/assets/note.txt";
    { std::ofstream edit(installed_asset);edit<<"local edit"; }
    CHECK(!install("base")); // Never overwrite different bytes at the same version.
    { std::ifstream in(installed_asset);std::string text;std::getline(in,text);CHECK(text=="local edit"); }
    { std::ofstream restore(installed_asset);restore<<"portable content"; }
    CHECK(!install("traversal"));CHECK(!install("invalid"));CHECK(!install("corrupt"));
    CHECK(rmod_feature_count(context)==3);rmod_feature_info info{};CHECK(rmod_feature_at(context,0,&info));CHECK(!rmod_feature_at(context,3,&info));
    CHECK(install("resource"));CHECK(rmod_enable(context,"resource","main",1));
    CHECK(!rmod_commit(context,original.c_str()));
    CHECK(!rmod_commit_verified(context,image));
    CHECK(rmod_resource_set(context,"resource","main","donor",original.c_str()));
    CHECK(rmod_enable(context,"dependent","main",1));CHECK(!rmod_commit(context,original.c_str()));
    CHECK(rmod_diagnostic_count(context)>0);rmod_diagnostic_info diagnostic{};CHECK(rmod_diagnostic_at(context,0,&diagnostic));
    CHECK(rmod_enable(context,"base","main",1));CHECK(!rmod_option_set(context,"base","main","level","4"));
    CHECK(rmod_option_set(context,"base","main","level","5"));CHECK(rmod_commit_verified(context,image));
    std::array<uint8_t,32> accepted{},after{};rmod_identity(context,accepted.data());
    CHECK(rmod_activate(context));CHECK(activations==1);
    CHECK(rmod_enable(context,"conflict","main",1));CHECK(!rmod_commit(context,original.c_str()));
    CHECK(!rmod_commit_bytes(context,data.data(),data.size())&&*rmod_error(context));
    CHECK(!rmod_commit_verified(context,image)&&*rmod_error(context));
    rmod_identity(context,after.data());CHECK(after==accepted);
    CHECK(rmod_enable(context,"conflict","main",0));
    CHECK(!rmod_commit(context,(root/"wrong.bin").string().c_str()));
    rmod_identity(context,after.data());CHECK(after==accepted);
    auto* independent=rmod_create();CHECK(independent);CHECK(initialize(independent,"other"));CHECK(rmod_feature_count(independent)==0);
    CHECK(rmod_initialize(independent,(root/"other").string().c_str(),"fixture",std::string(64,'0').c_str()));
    CHECK(!rmod_commit_verified(independent,image)&&std::strstr(rmod_error(independent),"does not match"));
    CHECK(!rmod_activate(independent));
    CHECK(rmod_feature_count(context)==4);rmod_destroy(independent);
    auto* reload=rmod_create();CHECK(reload);CHECK(initialize(reload,"catalog"));
    CHECK(rmod_register_plugin(reload,"base.plugin","video.renderer",plugin));CHECK(rmod_commit(reload,original.c_str()));
    rmod_identity(reload,after.data());CHECK(after==accepted);rmod_destroy(reload);
    Engine engine;const auto initial_ram=engine.ram,initial_cartridge=engine.cartridge;
    rmod_engine bus{&engine,"fixture",argv[2],begin,read,write,hook,finish};
    const uint8_t before[]={1,2},replacement[]={9,10},cart_before[]={8,7};
    rmod_patch patches[]={{"ram",0,before,replacement,2},{"cartridge",0,cart_before,replacement,2}};
    const rmod_hook hooks[]={{"native.callback"}};
    std::array<uint8_t,32> fingerprint{};
    auto wrong_engine=bus;wrong_engine.game_id="different";
    CHECK(!rmod_apply(context,patches,2,hooks,1,&wrong_engine,fingerprint.data()));CHECK(engine.writes==0);
    auto overlap=patches[0];rmod_patch overlapping[]={patches[0],overlap};
    CHECK(!rmod_apply(context,overlapping,2,nullptr,0,&bus,fingerprint.data()));CHECK(engine.writes==0);
    engine.ram[0]=0;CHECK(!rmod_apply(context,patches,2,hooks,1,&bus,fingerprint.data()));CHECK(engine.cartridge==initial_cartridge);engine.ram=initial_ram;
    engine.fail_write=2;CHECK(!rmod_apply(context,patches,2,hooks,1,&bus,fingerprint.data()));CHECK(engine.ram==initial_ram&&engine.cartridge==initial_cartridge);
    engine.fail_write=0;engine.fail_hook=true;CHECK(!rmod_apply(context,patches,2,hooks,1,&bus,fingerprint.data()));CHECK(engine.ram==initial_ram&&engine.cartridge==initial_cartridge&&engine.hooks==0);
    engine.fail_hook=false;engine.fail_write=2;engine.fail_restore=true;
    CHECK(rmod_apply(context,patches,2,hooks,1,&bus,fingerprint.data())==-1);
    engine.fail_write=0;engine.fail_restore=false;engine.ram=initial_ram;engine.cartridge=initial_cartridge;
    engine.fail_hook=false;CHECK(rmod_apply(context,patches,2,hooks,1,&bus,fingerprint.data())==1);CHECK(engine.ram[0]==9&&engine.cartridge[0]==9&&engine.commits==1);
    auto first_fingerprint=fingerprint;engine.ram=initial_ram;engine.cartridge=initial_cartridge;
    CHECK(rmod_apply(context,patches,2,hooks,1,&bus,fingerprint.data())==1);CHECK(fingerprint==first_fingerprint);
    // Catalog contents are bound to the identity, independent of host paths.
    std::ofstream(root/"catalog/packages/base/1/assets/note.txt")<<"different";
    CHECK(rmod_commit(context,original.c_str()));rmod_identity(context,after.data());CHECK(after!=accepted);
    CHECK(rmod_commit_verified(context,image));rmod_identity(context,accepted.data());CHECK(accepted==after);
    if(left_out(root,argv[2],data,image))return 1;
    rmod_verified_image_destroy(image);
    rmod_destroy(context);std::puts("package manifests, imports, identity, context isolation and guarded transactions passed");return 0;
}
