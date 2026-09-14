// Swathi BS, 2026-09-14
// Implements cache placement/replacement and the synchronized memory access seam.
#include "machine/cache.hpp"
#include <algorithm>
#include <cstring>
#include <stdexcept>

namespace isa {
Cache::Cache(const CacheConfig& c) : config_(c) {
    block_size_ = std::size_t{1} << c.block_exponent;
    ways_ = c.kind == CacheKind::direct_mapped ? 1 : c.kind == CacheKind::fully_associative
        ? std::max<std::size_t>(1, static_cast<std::size_t>(c.size_bytes) / block_size_)
        : std::size_t{1} << c.ways_exponent;
    set_count_ = std::max<std::size_t>(1, static_cast<std::size_t>(c.size_bytes) / (block_size_ * ways_));
    lines_.resize(set_count_ * ways_);
    for (Line& line : lines_) line.data.resize(block_size_);
}
std::size_t Cache::set_for(const std::uint64_t a) const { return static_cast<std::size_t>((a / block_size_) % set_count_); }
std::uint64_t Cache::tag_for(const std::uint64_t a) const { return a / block_size_; }
Cache::Line* Cache::find(const std::uint64_t a) { for (std::size_t i=0;i<ways_;++i) { Line& l=lines_[set_for(a)*ways_+i]; if(l.state!=MesiState::invalid&&l.tag==tag_for(a)) return &l; } return nullptr; }
const Cache::Line* Cache::find(const std::uint64_t a) const { return const_cast<Cache*>(this)->find(a); }
std::optional<std::byte> Cache::read(const std::uint64_t a) { Line* l=find(a); if(!l) return std::nullopt; l->age=++clock_; ++l->hits; return l->data[static_cast<std::size_t>(a%block_size_)]; }
void Cache::fill(const std::uint64_t a, const std::span<const std::byte> block, const MesiState state) {
    Line* victim=nullptr; const std::size_t base=set_for(a)*ways_;
    for(std::size_t i=0;i<ways_;++i) if(lines_[base+i].state==MesiState::invalid){victim=&lines_[base+i];break;}
    if(!victim) victim=&*std::min_element(lines_.begin()+static_cast<std::ptrdiff_t>(base),lines_.begin()+static_cast<std::ptrdiff_t>(base+ways_),[this](const Line&a,const Line&b){return config_.eviction_policy==EvictionPolicy::lfu?a.hits<b.hits:a.age<b.age;});
    victim->tag=tag_for(a); victim->age=++clock_; victim->hits=0; victim->state=state; victim->dirty=false;
    std::copy_n(block.begin(), std::min(block.size(), victim->data.size()), victim->data.begin());
}
void Cache::write(const std::uint64_t a,const std::byte v,const MesiState s){if(Line*l=find(a)){l->data[static_cast<std::size_t>(a%block_size_)]=v;l->state=s;l->dirty=config_.write_policy==WritePolicy::write_back;l->age=++clock_;}}
void Cache::invalidate(const std::uint64_t a){if(Line*l=find(a))l->state=MesiState::invalid;}
MesiState Cache::state(const std::uint64_t a)const{if(const Line*l=find(a))return l->state;return MesiState::invalid;}

MemorySystem::MemorySystem(Machine& m,const Config& c):machine_(m),config_(c),l3_(c.caches[2]),reservations_(m.hart_count()){
    for(std::size_t i=0;i<m.hart_count();++i){l1_.emplace_back(c.caches[0]);l2_.emplace_back(c.caches[1]);mmus_.emplace_back(m,m.hart(i),static_cast<std::size_t>(c.tlb_slots),c.tlb_eviction,c.mmu==Toggle::on);}
}
std::uint64_t MemorySystem::physical(const std::size_t h,const std::uint32_t a,const AccessType access){return mmus_.at(h).translate(a,access);}
void MemorySystem::check(const std::size_t h,const std::uint64_t a,const std::size_t n){if(a>machine_.memory_size()||n>machine_.memory_size()-a){machine_.hart(h).park(HartStatus::access_fault);throw std::out_of_range("physical access outside RAM");}}
std::vector<std::byte> MemorySystem::read(const std::size_t h,const std::uint32_t a,const std::size_t n,const AccessType access){std::lock_guard lock(mutex_);const auto p=physical(h,a,access);check(h,p,n);std::vector<std::byte> out(n);for(std::size_t i=0;i<n;++i){const auto pa=p+i;std::optional<std::byte> found;if(config_.cache_levels>0)found=l1_[h].read(pa);if(!found&&config_.cache_levels>1)found=l2_[h].read(pa);if(!found&&config_.cache_levels>2)found=l3_.read(pa);out[i]=found?*found:machine_.memory(static_cast<std::size_t>(pa),1).front();for(std::size_t level=0;level<config_.cache_levels;++level){const auto block_size=std::size_t{1}<<config_.caches[level].block_exponent;const auto start=pa&~static_cast<std::uint64_t>(block_size-1);const auto count=std::min<std::size_t>(block_size,machine_.memory_size()-start);Cache& cache=level==0?l1_[h]:level==1?l2_[h]:l3_;if(cache.state(pa)==MesiState::invalid)cache.fill(pa,machine_.memory(static_cast<std::size_t>(start),count),MesiState::exclusive);}}return out;}
void MemorySystem::invalidate_others(const std::size_t owner,const std::uint64_t a){for(std::size_t h=0;h<l1_.size();++h)if(h!=owner){l1_[h].invalidate(a);l2_[h].invalidate(a);}for(auto&r:reservations_)if(r&&*r==a)r.reset();}
void MemorySystem::write(const std::size_t h,const std::uint32_t a,const std::span<const std::byte> value){std::lock_guard lock(mutex_);const auto p=physical(h,a,AccessType::store);check(h,p,value.size());for(std::size_t i=0;i<value.size();++i){machine_.memory(static_cast<std::size_t>(p+i),1).front()=value[i];if(config_.cache_levels>0)l1_[h].write(p+i,value[i],MesiState::modified);if(config_.cache_levels>1)l2_[h].write(p+i,value[i],MesiState::modified);if(config_.cache_levels>2)l3_.write(p+i,value[i],MesiState::modified);invalidate_others(h,p+i);}}
std::uint32_t MemorySystem::load_reserved(const std::size_t h,const std::uint32_t a){auto bytes=read(h,a,4,AccessType::load);std::uint32_t value{};std::memcpy(&value,bytes.data(),4);std::lock_guard lock(mutex_);reservations_[h]=physical(h,a,AccessType::load);return value;}
bool MemorySystem::store_conditional(const std::size_t h,const std::uint32_t a,const std::uint32_t value){const auto p=physical(h,a,AccessType::store);{std::lock_guard lock(mutex_);if(!reservations_[h]||*reservations_[h]!=p)return false;reservations_[h].reset();}const auto bytes=std::as_bytes(std::span{&value,1});write(h,a,bytes);return true;}
std::uint32_t MemorySystem::atomic(const std::size_t h,const std::uint32_t a,const std::function<std::uint32_t(std::uint32_t)>& op){const auto old=load_reserved(h,a);const auto value=op(old);if(!store_conditional(h,a,value))throw std::runtime_error("atomic reservation lost");return old;}
} // namespace isa
