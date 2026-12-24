#pragma once
#include "OmnisourceIntegrity.h"
#include "OmnisourceProtected.h"
#include "OmnisourceMetadata.h"
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <system_error>
namespace cosmos::omnisource::library {
namespace fs = std::filesystem;
inline constexpr std::array<const char*,4> categories{"Acoustic","Synthesizers","Textures","User"};
inline constexpr size_t catalogueLimit=1024;
inline bool bankExtension(const fs::path& path) {
    auto ext=path.extension().string();
    for(auto& c:ext) if(c>='A'&&c<='Z') c=char(c-'A'+'a');
    return ext==".omnisource";
}
inline constexpr size_t catalogueDepth=12;
inline bool validRelative(const fs::path& path) {
    if(path.empty()||path.has_root_path()||!bankExtension(path))return false;
    size_t count=0;
    for(const auto& part:path)
        if(part.empty()||part=="."||part==".."||++count>catalogueDepth)return false;
    return true;
}
// Resolve only within the configured directory; symlinks cannot escape it.
inline std::optional<fs::path> resolve(const fs::path& root,const fs::path& relative) {
    if(!root.is_absolute()||!validRelative(relative))return {};
    std::error_code ec;
    auto base=fs::canonical(root,ec);if(ec)return {};
    auto file=fs::canonical(base/relative,ec);if(ec)return {};
    if(!validRelative(file.lexically_relative(base))||!fs::is_regular_file(file,ec)||ec)return {};
    return file;
}
inline fs::path relativeTo(const fs::path& root,const fs::path& file) {
    if(!root.is_absolute()||!file.is_absolute())return {};
    auto relative=file.lexically_normal().lexically_relative(root.lexically_normal());
    if(!validRelative(relative))return {};
    return relative;
}
struct Bank {fs::path relative;Metadata metadata;int64_t checksum=0;};
inline std::optional<Bank> inspect(const fs::path& root,const fs::path& relative) {
    auto file=resolve(root,relative);if(!file)return {};
    bool encrypted=false;auto opened=protected_bank::open(*file,encrypted);
    if(!opened){
        if(!encrypted)return {};
        auto u=relative.stem().u8string();
        return Bank{relative,Metadata{std::string(reinterpret_cast<const char*>(u.c_str()))+" (verrouillé)","Protected","",""},-1};
    }
    auto& in=*opened;
    std::vector<Entry> index;uint32_t crc=0;uint64_t size=0;
    if(!in||!inspectSealed(in,index,crc,size))return {};
    const auto entry=std::find_if(index.begin(),index.end(),[](auto e){return e.kind==Kind::manifest;});
    if(entry==index.end()||entry->size>8192)return {};
    std::vector<uint8_t> bytes(size_t(entry->size));Metadata metadata;
    if(!readSlice(in,*entry,0,bytes)||!decodeMetadata(bytes,metadata)||!metadataReferences(metadata,index))return {};
    return Bank{relative,std::move(metadata),crc};
}
// Metadata-only scan; full CRC and sample validation remain in the loader.
inline std::vector<Bank> scan(const fs::path& root,bool* complete=nullptr) {
    std::vector<Bank> result;
    if(complete)*complete=false;
    if(!root.is_absolute())return result;
    std::error_code ec;
    fs::recursive_directory_iterator it(root,fs::directory_options::none,ec),end;
    if(ec)return result;
    size_t examined=0;bool exhaustive=true;
    for(;it!=end&&!ec;it.increment(ec)){
        if(examined++>=catalogueLimit){exhaustive=false;break;}
        const auto status=it->symlink_status(ec);if(ec)break;
        const auto name=it->path().filename().u8string();
        if(fs::is_symlink(status)){it.disable_recursion_pending();continue;}
        if(fs::is_directory(status)){
            if(it.depth()+1>=int(catalogueDepth)||name.starts_with(u8".")){it.disable_recursion_pending();if(!name.starts_with(u8"."))exhaustive=false;}
            continue;
        }
        if(!fs::is_regular_file(status)||!bankExtension(it->path()))continue;
        auto relative=it->path().lexically_relative(root);
        if(validRelative(relative))if(auto bank=inspect(root,relative))result.push_back(std::move(*bank));
    }
    if(complete)*complete=exhaustive&&!ec;
    std::sort(result.begin(),result.end(),[](const auto& a,const auto& b){return a.relative<b.relative;});
    return result;
}

// Return an exact existing copy of a newly converted sealed container. Never
// deduplicate merely by name, size or CRC; never remove existing banks.
inline std::optional<fs::path> exactDuplicate(const fs::path& root,const fs::path& generated){
 auto current=inspect(root,relativeTo(root,generated));if(!current)return {};
 std::error_code ec;const auto size=fs::file_size(generated,ec);if(ec)return {};
 for(const auto& bank:scan(root)){
  if(bank.checksum!=current->checksum)continue;
  auto path=resolve(root,bank.relative);if(!path||*path==fs::canonical(generated,ec)||ec)continue;
  if(fs::file_size(*path,ec)!=size||ec)continue;
  std::ifstream a(generated,std::ios::binary),b(*path,std::ios::binary);
  std::array<char,65536> x{},y{};uint64_t left=size;bool same=bool(a)&&bool(b);
  while(same&&left){const auto n=std::streamsize(std::min<uint64_t>(left,x.size()));a.read(x.data(),n);b.read(y.data(),n);
   same=a.gcount()==n&&b.gcount()==n&&std::equal(x.begin(),x.begin()+n,y.begin());left-=uint64_t(n);}
  if(same)return path;
 }
 return {};
}
// Full CRC (and GCM tags for protected containers). No extraction or decoding to disk.
inline bool verifyBank(const fs::path& file, uint32_t* checksum=nullptr) {
    bool encrypted=false;auto in=protected_bank::open(file,encrypted);
    std::vector<Entry> index;uint32_t crc=0;
    if(!in||!openVerified(*in,index,&crc))return false;
    auto manifest=std::find_if(index.begin(),index.end(),[](auto e){return e.kind==Kind::manifest;});
    if(manifest==index.end()||manifest->size>8192)return false;
    std::vector<uint8_t> bytes(size_t(manifest->size));Metadata m;
    if(!readSlice(*in,*manifest,0,bytes)||!decodeMetadata(bytes,m)||!metadataReferences(m,index))return false;
    if(checksum)*checksum=crc;return true;
}
inline std::optional<fs::path> locate(const fs::path& root,const fs::path& relative,int64_t checksum){
    if(checksum<0)return resolve(root,relative);
    if(auto bank=inspect(root,relative);bank&&bank->checksum==checksum)return resolve(root,relative);
    std::optional<fs::path> match;
    bool complete=false;auto banks=scan(root,&complete);if(!complete)return {};
    for(const auto& bank:banks)if(bank.checksum==checksum){
        if(match)return {}; // ambiguous: never choose silently
        match=resolve(root,bank.relative);
    }
    return match;
}
enum class InstallResult { success, invalid, unavailable, exists, io, integrity };
// Stage within destination directory, then publish by exclusive hard link (no overwrite).
// Filesystems without hard-link support fail safely; source and installed banks stay intact.
inline InstallResult install(const fs::path& root,const fs::path& source,const fs::path& relative){
    std::error_code ec;
    if(!root.is_absolute()||!validRelative(relative)||!fs::is_regular_file(source,ec)||ec)return InstallResult::invalid;
    auto base=fs::canonical(root,ec);if(ec)return InstallResult::unavailable;
    auto dir=base/relative.parent_path();
    fs::create_directories(dir,ec);if(ec)return InstallResult::unavailable;
    auto actual=fs::canonical(dir,ec);if(ec||actual!=dir)return InstallResult::unavailable;
    auto dest=base/relative;
    if(fs::exists(fs::symlink_status(dest,ec)))return InstallResult::exists;
    // Create a unique staging directory atomically; do not follow a preexisting symlink.
    std::array<unsigned char,16> random{};
    if(RAND_bytes(random.data(),int(random.size()))!=1)return InstallResult::io;
    std::string name=".install-";constexpr char hex[]="0123456789abcdef";
    for(auto byte:random){name+=hex[byte>>4];name+=hex[byte&15];}
    auto stage=dir/name;ec.clear();if(!fs::create_directory(stage,ec)||ec)return InstallResult::io;
    struct Cleanup{fs::path path;~Cleanup(){std::error_code e;fs::remove_all(path,e);}} cleanup{stage};
    auto copy=stage/"bank.omnisource";
    if(!fs::copy_file(source,copy,fs::copy_options::none,ec)||ec)return InstallResult::io;
    if(!verifyBank(copy))return InstallResult::integrity;
    fs::create_hard_link(copy,dest,ec);
    if(ec)return fs::exists(fs::symlink_status(dest))?InstallResult::exists:InstallResult::io;
    return InstallResult::success;
}
}
