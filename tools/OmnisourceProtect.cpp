#include "OmnisourceProtected.h"
#include <iostream>
using namespace cosmos::omnisource::protected_bank;
int main(int argc,char** argv){
 namespace fs=std::filesystem;
 if(argc!=4){std::cerr<<"Usage: OmnisourceProtect KEYFILE INPUT.omnisource OUTPUT.omnisource\n";return 2;}
 try{
  Key key;if(!readKey(fs::u8path(argv[1]),key)){std::cerr<<"A 32-byte private key file is required.\n";return 3;}
  auto source=fs::u8path(argv[2]),dest=fs::u8path(argv[3]);
  if(fs::exists(dest)){std::cerr<<"Output already exists.\n";return 4;}
  std::array<uint8_t,16> random{};if(RAND_bytes(random.data(),random.size())!=1)return 5;
  std::string suffix=".pending-";for(auto c:random){constexpr char hex[]="0123456789abcdef";suffix+=hex[c>>4];suffix+=hex[c&15];}
  auto pending=dest;pending+=suffix;
  if(!fs::create_directory(pending))return 5;
  struct Guard{fs::path p;~Guard(){std::error_code e;fs::remove_all(p,e);}} guard{pending};
  auto tmp=pending/"encrypted";
  {std::ifstream in(source,std::ios::binary);std::ofstream out(tmp,std::ios::binary);
   if(!in||!out||!seal(in,out,key))return 6;}
  // Verify authentication and the complete original sealed CRC before delivery.
  {Reader check(tmp,key);std::vector<cosmos::omnisource::Entry> index;if(!check||!cosmos::omnisource::openVerified(check,index))return 7;}
  // Hard link is atomic and never replaces an existing destination.
  fs::create_hard_link(tmp,dest);
  std::cout<<"Protected container created and verified.\n";return 0;
 }catch(const std::exception&){std::cerr<<"Protection failed (file access or unsupported filesystem).\n";return 8;}
}
