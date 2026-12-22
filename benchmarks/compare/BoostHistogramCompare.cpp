// Optional head-to-head against Boost.Histogram; not built by CMake (WhyNot takes no dependency).
// Build: c++ -std=c++17 -O3 -DNDEBUG -Iinclude -isystem /path/to/boost_1_87_0 benchmarks/compare/BoostHistogramCompare.cpp
// Run with no argument for uniform input, with any argument for 90% repeats.
#include <whynot/buffered_tracker.hpp>
#include <whynot/tracker.hpp>
#include <boost/histogram.hpp>
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <random>
#include <vector>
namespace bh = boost::histogram;
enum class R8 : unsigned char { a,b,c,d,e,f,g,h,count };
template<class T> inline void Esc(T* p){ asm volatile("" : "+r"(p) :: "memory"); }
constexpr int P=4;
int main(int argc,char**argv){
  const bool runs = argc>1;
  std::mt19937_64 g(std::random_device{}());
  std::vector<R8> in(1<<20); std::vector<int> iv(in.size());
  for(std::size_t i=0;i<in.size();++i){ unsigned v = (runs && i>0 && g()%10) ? static_cast<unsigned>(in[i-1]) : g()%8; in[i]=static_cast<R8>(v); iv[i]=int(v);}
  std::array<std::uint64_t,8> ref{}; for(auto x:in) ++ref[(unsigned)x];
  const char* names[]={"whynot reject loop","whynot reject_many","whynot buffered","boost histogram h(x) loop","boost histogram fill(span)","plain array ++"};
  std::vector<double> t[6]; int order[6]={0,1,2,3,4,5};
  bool ok=true;
  for(int r=0;r<21;++r){
    std::shuffle(order,order+6,g);
    for(int v:order){
      std::array<std::uint64_t,8> got{};
      auto s=std::chrono::steady_clock::now(); std::chrono::steady_clock::time_point e;
      if(v==0){ whynot::tracker<R8> k; for(int p=0;p<P;++p){const R8*d=in.data();Esc(d);for(std::size_t i=0;i<in.size();++i)k.reject(d[i]);} e=std::chrono::steady_clock::now(); auto sn=k.snapshot(); for(int i=0;i<8;++i)got[i]=sn[(R8)i]; }
      else if(v==1){ whynot::tracker<R8> k; for(int p=0;p<P;++p){const R8*d=in.data();Esc(d);k.reject_many(d,in.size());} e=std::chrono::steady_clock::now(); auto sn=k.snapshot(); for(int i=0;i<8;++i)got[i]=sn[(R8)i]; }
      else if(v==2){ whynot::buffered_tracker<R8> k; for(int p=0;p<P;++p){const R8*d=in.data();Esc(d);for(std::size_t i=0;i<in.size();++i)k.reject(d[i]);} auto sn=k.snapshot(); e=std::chrono::steady_clock::now(); for(int i=0;i<8;++i)got[i]=sn[(R8)i]; }
      else if(v==3){ auto h=bh::make_histogram_with(bh::dense_storage<std::uint64_t>(), bh::axis::integer<int,bh::use_default,bh::axis::option::none_t>(0,8)); for(int p=0;p<P;++p){const int*d=iv.data();Esc(d);for(std::size_t i=0;i<iv.size();++i)h(d[i]);} e=std::chrono::steady_clock::now(); for(int i=0;i<8;++i)got[i]=h.at(i); }
      else if(v==4){ auto h=bh::make_histogram_with(bh::dense_storage<std::uint64_t>(), bh::axis::integer<int,bh::use_default,bh::axis::option::none_t>(0,8)); for(int p=0;p<P;++p){const int*d=iv.data();Esc(d);h.fill(std::vector<int>(d,d+iv.size()));} e=std::chrono::steady_clock::now(); for(int i=0;i<8;++i)got[i]=h.at(i); }
      else { std::array<std::uint64_t,8> a{}; for(int p=0;p<P;++p){const R8*d=in.data();Esc(d);for(std::size_t i=0;i<in.size();++i)++a[(unsigned)d[i]&7];} e=std::chrono::steady_clock::now(); got=a; }
      for(int i=0;i<8;++i) if(got[i]!=ref[i]*P) ok=false;
      t[v].push_back(std::chrono::duration<double,std::nano>(e-s).count()/(double(P)*in.size()));
    }}
  std::printf("%s input, 1M x %d passes, 21 interleaved rounds, counts %s\n", runs?"runs90":"uniform", P, ok?"verified":"MISMATCH");
  for(int v=0;v<6;++v){ std::sort(t[v].begin(),t[v].end()); std::printf("  %-28s median %.3f  IQR %.3f ns/element\n",names[v],t[v][10],t[v][15]-t[v][5]); }
}
