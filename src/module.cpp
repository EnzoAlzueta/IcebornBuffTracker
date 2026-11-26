#include "hud_timers.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <initializer_list>

namespace {
constexpr uint64_t playerRoot=0x050139a0, zoneRoot=0x0500eca0;
constexpr uint64_t addressLimit=0x800000000000;
constexpr size_t toolCount=20;

template<class T> bool read(const IcebornFrame& frame,uint64_t address,T& value) {
    return address>=0x10000 && address<=addressLimit-sizeof(T) &&
        frame.read_exact(frame.context,address,&value,static_cast<uint32_t>(sizeof(T)))!=0;
}
uint64_t follow(const IcebornFrame& frame,uint64_t address,std::initializer_list<uint64_t> offsets) {
    for(auto offset:offsets) {
        uint64_t pointer{};
        if(!read(frame,address,pointer) || pointer<0x10000 || pointer>=addressLimit-offset)return 0;
        address=pointer+offset;
    }
    return address;
}
uint32_t seconds(float value) {
    return std::isfinite(value) && value>0 && value<=3600 ? static_cast<uint32_t>(std::ceil(value)) : 0;
}

uint32_t sampleHud(const IcebornFrame* frame,IcebornHudTimer* out,uint32_t capacity) {
    if(!frame || frame->size!=sizeof(*frame) || frame->profile!=421810 || !frame->generation ||
       !frame->read_exact || frame->image_base<0x10000 ||
       frame->image_base>=addressLimit-playerRoot || !out || !capacity)return 0;
    const auto& source=*frame;
    const bool quest=source.quest>0 && source.state==2;
    int stage{};
    if(!quest && (!(source.state==0 || (source.state==2 && source.quest<=0)) ||
                  !read(source,follow(source,source.image_base+zoneRoot,{0xaed0}),stage) ||
                  stage!=109))return 0;

    const auto player=source.image_base+playerRoot;
    const auto actor=follow(source,player,{0x50,0});
    if(!actor)return 0;
    std::array<IcebornHudTimer,ICEBORN_MAX_HUD_TIMERS> rows{};
    uint32_t count=0;
    const auto weapon=follow(source,actor+0xc0,{0x8,0x78,0x2e8});
    const auto equipment=follow(source,actor+0x80,{0x80,0x18,0x460});
    std::array<int32_t,2> slots{},checkSlots{};
    std::array<float,toolCount*2> active{},cooldown{};
    if(weapon && equipment && read(source,weapon+0x34,slots) &&
       read(source,equipment+0x99c,cooldown) && read(source,equipment+0xa8c,active) &&
       read(source,weapon+0x34,checkSlots) && checkSlots==slots &&
       follow(source,actor+0xc0,{0x8,0x78,0x2e8})==weapon &&
       follow(source,actor+0x80,{0x80,0x18,0x460})==equipment) {
        for(size_t slot=0;slot<slots.size();++slot) {
            const auto id=slots[slot];
            if((id!=3 && id!=1) || (slot && id==slots[0]))continue;
            const uint32_t effect=id==3?ICEBORN_ROCKSTEADY:ICEBORN_TEMPORAL;
            const uint32_t anchor=slot==0?ICEBORN_FIRST_MANTLE_SLOT:ICEBORN_SECOND_MANTLE_SLOT;
            if(seconds(active[id]) && active[id]<=active[id+toolCount]) {
                rows[count++]={effect,ICEBORN_TIMER_ACTIVE,anchor,active[id],active[id+toolCount]};
            } else if(active[id]==0) {
                if(seconds(cooldown[id]) && cooldown[id]<=cooldown[id+toolCount])
                    rows[count++]={effect,ICEBORN_TIMER_RECHARGING,anchor,cooldown[id],cooldown[id+toolCount]};
            }
        }
    }
    const auto effects=follow(source,actor+0x7d20,{0});
    struct Attack { float remaining; int32_t variant; } seed{};
    float powder{};
    constexpr float attackDuration=180.0f;
    if(effects) {
        const bool seedRead=read(source,effects+0x6a0,seed);
        const bool powderRead=read(source,effects+0x6c4,powder);
        if(follow(source,actor+0x7d20,{0})==effects) {
            if(seedRead && seed.variant==10 && seconds(seed.remaining))
                rows[count++]={ICEBORN_MIGHT_SEED,ICEBORN_TIMER_ACTIVE,ICEBORN_BUFF_ICON,seed.remaining,attackDuration};
            if(powderRead && seconds(powder) && powder<=attackDuration)
                rows[count++]={ICEBORN_DEMON_POWDER,ICEBORN_TIMER_ACTIVE,ICEBORN_BUFF_ICON,powder,attackDuration};
        }
    }
    if(follow(source,player,{0x50,0})!=actor)return 0;
    int finalStage{};
    if(!quest && (!read(source,follow(source,source.image_base+zoneRoot,{0xaed0}),finalStage) ||
                  finalStage!=stage))return 0;
    if(count>capacity)count=capacity;
    for(uint32_t i=0;i<count;++i)out[i]=rows[i];
    return count;
}

uint32_t sample(const IcebornFrame* frame,IcebornTimerRow* out,uint32_t capacity) {
    if(!out || !capacity)return 0;
    std::array<IcebornHudTimer,ICEBORN_MAX_HUD_TIMERS> rows{};
    const auto count=sampleHud(frame,rows.data(),static_cast<uint32_t>(rows.size()));
    uint32_t written=0;
    for(uint32_t i=0;i<count && written<capacity;++i) {
        const auto& row=rows[i];
        if(row.effect!=ICEBORN_DEMON_POWDER)
            out[written++]={row.effect,row.state,seconds(row.remaining)};
    }
    return written;
}

uint32_t layout(const IcebornHudTimer* timers,const IcebornHudIconBounds* icons,uint32_t count,
                float scale,IcebornHudBar* out,uint32_t capacity) {
    if(!timers || !icons || !out || !std::isfinite(scale) || scale<=0 || scale>8)return 0;
    const float height=std::max(1.0f,2*scale);
    const float gap=std::max(1.0f,scale);
    std::array<uint64_t,ICEBORN_MAX_HUD_TIMERS> drawnBuffs{};
    uint32_t written=0;
    for(uint32_t i=0;i<std::min(count,ICEBORN_MAX_HUD_TIMERS) && written<capacity;++i) {
        const auto& timer=timers[i];
        const auto& icon=icons[i];
        const float width=icon.right-icon.left;
        if(timer.state!=ICEBORN_TIMER_ACTIVE || !seconds(timer.remaining) || !seconds(timer.duration) ||
           timer.anchor>ICEBORN_SECOND_MANTLE_SLOT || !icon.instance ||
           !std::isfinite(width) || width<=0 || !std::isfinite(icon.top) ||
           !std::isfinite(icon.bottom) || icon.bottom<=icon.top)continue;

        float top=icon.bottom+gap;
        if(timer.anchor==ICEBORN_BUFF_ICON) {
            const auto stacked=std::count(drawnBuffs.begin(),drawnBuffs.end(),icon.instance);
            top=icon.top-static_cast<float>(stacked+1)*(height+gap);
            drawnBuffs[written]=icon.instance;
        }
        const auto fill=width*std::min(1.0f,timer.remaining/timer.duration);
        out[written++]={icon.left,top,width,height,fill,timer.remaining<=10.0f};
    }
    return written;
}

constexpr IcebornTimerModule module{sizeof(IcebornTimerModule),ICEBORN_TIMER_ABI,200,sample};
constexpr IcebornHudTimerModule hudModule{sizeof(IcebornHudTimerModule),ICEBORN_HUD_TIMER_ABI,200,sampleHud,layout};
}

extern "C" __declspec(dllexport) const IcebornTimerModule* IcebornQueryTimerModule(uint32_t abi) {
    return abi==ICEBORN_TIMER_ABI?&module:nullptr;
}

extern "C" __declspec(dllexport) const IcebornHudTimerModule* IcebornQueryHudTimerModule(uint32_t abi) {
    return abi==ICEBORN_HUD_TIMER_ABI?&hudModule:nullptr;
}
