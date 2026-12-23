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
inline bool validRelative(const fs::path& path) {
    if(path.empty()||path.has_root_path()||!bankExtension(path))return false;
    size_t count=0;
    for(const auto& part:path) {
        if(part.empty()||part=="."||part==".."||++count>2)return false;
        if(count==1&&path.has_parent_path()&&
           std::none_of(categories.begin(),categories.end(),[&](auto c){return part==c;}))return false;
    }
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
inline std::vector<Bank> scan(const fs::path& root) {
    std::vector<Bank> result;
    size_t examined=0;
    auto scanDir=[&](const fs::path& relative){
        std::error_code ec;fs::directory_iterator it(root/relative,ec),end;
        for(;!ec&&it!=end&&examined<catalogueLimit;it.increment(ec)){
            ++examined;
            auto p=relative/it->path().filename();
            if(validRelative(p))if(auto bank=inspect(root,p))result.push_back(std::move(*bank));
        }
    };
    if(!root.is_absolute())return result;
    scanDir({});
    for(auto category:categories)scanDir(category);
    std::sort(result.begin(),result.end(),[](const auto& a,const auto& b){return a.relative<b.relative;});
    return result;
}
}
