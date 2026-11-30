#include "hud_timers.h"
#include "../dependencies/core/hud-timer-dev.2/iceborn_extended_effects.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <chrono>
#include <cstring>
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

constexpr size_t itemCount=2+ICEBORN_HOT_DRINK-ICEBORN_DASH_JUICE+1;
enum class StatusSource { Melody, PlayerEffect, EquipmentEffect };
struct StatusField { StatusSource source; unsigned offset; };
constexpr StatusField statusFields[]{
#include "status_fields.inc"
};
static_assert(std::size(statusFields)==ICEBORN_STATUS_COUNT);
static_assert(2+itemCount+ICEBORN_STATUS_COUNT<=ICEBORN_EXTENDED_HUD_CAPACITY);
size_t itemIndex(uint32_t effect) {
    if(effect>=ICEBORN_STATUS_FIRST)return itemCount+effect-ICEBORN_STATUS_FIRST;
    if(effect==ICEBORN_MIGHT_SEED)return 0;
    if(effect==ICEBORN_DEMON_POWDER)return 1;
    return 2+effect-ICEBORN_DASH_JUICE;
}
struct ItemHistory {
    uint64_t actor{},effects{},gear{},generation{};
    int quest{},stage{};
    std::chrono::steady_clock::time_point time{};
    std::array<float,itemCount+ICEBORN_STATUS_COUNT> remaining{},duration{};
};
// The host serializes sampling. Only adjacent, readable samples can bracket a use or refresh.
thread_local ItemHistory lastItems;
constexpr unsigned firstStatus=0x690;
using PlayerStatus=std::array<float,(0x7cc-firstStatus)/4>;

// Each group is a single bounded read. Missing groups leave their individual timers unavailable.
template<class Append>
void readStatusTimers(const IcebornFrame& frame,uint64_t actor,uint64_t effects,const PlayerStatus* playerStatus,
                      ItemHistory& history,Append append) {
    constexpr uint32_t firstMelody=0x38,firstGear=0xfc4;
    std::array<float,75> melodies{};
    std::array<float,2> gearStatus{};
    const bool hasMelodies=read(frame,effects+firstMelody,melodies);
    const auto gear=follow(frame,actor+0x12608,{0});
    const bool hasGear=gear && read(frame,gear+firstGear,gearStatus) && follow(frame,actor+0x12608,{0})==gear;
    history.gear=hasGear?gear:0;
    for(uint32_t i=0;i<std::size(statusFields);++i) {
        const auto& field=statusFields[i];
        const auto effect=ICEBORN_STATUS_FIRST+i;
        switch(field.source) {
        case StatusSource::Melody:
            if(hasMelodies)append(effect,melodies[(field.offset-firstMelody)/4]);
            break;
        case StatusSource::PlayerEffect:
            if(playerStatus)append(effect,(*playerStatus)[(field.offset-firstStatus)/4]);
            break;
        case StatusSource::EquipmentEffect:
            if(hasGear)append(effect,gearStatus[(field.offset-firstGear)/4]);
            break;
        }
    }
}
uint32_t sampleEffects(const IcebornFrame* frame,IcebornHudTimer* out,uint32_t capacity,bool extended) {
    ItemHistory previous{},current{};
    current.remaining.fill(-1.f);
    if(extended) {previous=lastItems;lastItems={};}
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
    std::array<IcebornHudTimer,ICEBORN_EXTENDED_HUD_CAPACITY> rows{};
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
            if(id<0 || id>=static_cast<int>(toolCount) || (slot && id==slots[0]))continue;
            if(!extended && id!=1 && id!=3)continue;
            uint32_t effect=ICEBORN_TOOL_FIRST+id;
            if(id==3)effect=ICEBORN_ROCKSTEADY;
            if(id==1)effect=ICEBORN_TEMPORAL;
            const uint32_t anchor=slot==0?ICEBORN_FIRST_MANTLE_SLOT:ICEBORN_SECOND_MANTLE_SLOT;
            if(seconds(active[id]) && seconds(active[id+toolCount]) && active[id]<=active[id+toolCount]) {
                rows[count++]={effect,ICEBORN_TIMER_ACTIVE,anchor,active[id],active[id+toolCount]};
            } else if(active[id]==0) {
                if(seconds(cooldown[id]) && seconds(cooldown[id+toolCount]) && cooldown[id]<=cooldown[id+toolCount])
                    rows[count++]={effect,ICEBORN_TIMER_RECHARGING,anchor,cooldown[id],cooldown[id+toolCount]};
            }
        }
    }
    const auto effects=follow(source,actor+0x7d20,{0});
    const auto beforeItems=count;
    struct Attack { float remaining; int32_t variant; } seed{};
    float powder{};
    constexpr float attackDuration=180.0f;
    if(effects) {
        PlayerStatus status{};
        const bool hasStatus=extended && read(source,effects+firstStatus,status);
        const auto readItem=[&](unsigned offset,auto& value) {
            if(!hasStatus)return read(source,effects+offset,value);
            const auto index=(offset-firstStatus)/4;
            if(index>=status.size() || sizeof(value)>(status.size()-index)*sizeof(float))return false;
            std::memcpy(&value,status.data()+index,sizeof(value));
            return true;
        };
        const auto append=[&](uint32_t effect,float remaining,float duration=0.f) {
            if(extended)current.remaining[itemIndex(effect)]=remaining;
            if(seconds(remaining))rows[count++]={effect,ICEBORN_TIMER_ACTIVE,ICEBORN_BUFF_ICON,remaining,duration};
        };
        const bool seedRead=readItem(0x6a0,seed);
        const bool powderRead=readItem(0x6c4,powder);
        if(seedRead)append(ICEBORN_MIGHT_SEED,seed.variant==10?seed.remaining:0.f,attackDuration);
        if(powderRead)append(ICEBORN_DEMON_POWDER,powder,attackDuration);
        if(extended) {
            if(seedRead)append(ICEBORN_MIGHT_PILL,seed.variant==25?seed.remaining:0.f);
            struct Defense { float remaining; int32_t variant,reserved,pill; } defense{};
            if(readItem(0x6b0,defense)) {
                append(ICEBORN_ADAMANT_PILL,defense.pill==1?defense.remaining:0.f);
                append(ICEBORN_ADAMANT_SEED,defense.pill!=1 && defense.variant==20?defense.remaining:0.f);
            }
            struct ItemField { unsigned offset,effect; };
            constexpr ItemField fields[]={{0x690,ICEBORN_DASH_JUICE},{0x698,ICEBORN_ASTERA_JERKY},
                {0x6c8,ICEBORN_HARDSHELL_POWDER},{0x6ec,ICEBORN_COOL_DRINK},{0x6f0,ICEBORN_HOT_DRINK}};
            for(const auto& field:fields) {
                float remaining{};
                if(readItem(field.offset,remaining))append(field.effect,remaining);
            }
            readStatusTimers(source,actor,effects,hasStatus?&status:nullptr,current,append);
        }
        if(follow(source,actor+0x7d20,{0})!=effects) {count=beforeItems;current.remaining.fill(-1.f);}
    }
    if(follow(source,player,{0x50,0})!=actor)return 0;
    int finalStage{};
    if(!quest && (!read(source,follow(source,source.image_base+zoneRoot,{0xaed0}),finalStage) ||
                  finalStage!=stage))return 0;
    if(extended && effects) {
        current.actor=actor;current.effects=effects;current.generation=frame->generation;
        current.quest=frame->quest;current.stage=stage;current.time=std::chrono::steady_clock::now();
        const bool adjacent=previous.actor==actor && previous.effects==effects &&
            previous.generation==current.generation && previous.quest==current.quest && previous.stage==stage &&
            current.time-previous.time<std::chrono::milliseconds(500);
        for(uint32_t i=beforeItems;i<count;++i) {
            auto& row=rows[i];
            const auto slot=itemIndex(row.effect);
            const float prior=previous.remaining[slot];
            const bool changedGear=row.effect>=ICEBORN_STATUS_FIRST &&
                statusFields[row.effect-ICEBORN_STATUS_FIRST].source==StatusSource::EquipmentEffect &&
                previous.gear!=current.gear;
            if(adjacent && !changedGear && (prior==0.f || seconds(prior))) {
                // Use the game's first positive reading after activation or reapplication.
                current.duration[slot]=row.remaining>prior?std::ceil(row.remaining):previous.duration[slot];
            }
            row.duration=current.duration[slot];
        }
        lastItems=current;
    }
    if(count>capacity)count=capacity;
    for(uint32_t i=0;i<count;++i)out[i]=rows[i];
    return count;
}

uint32_t sampleHud(const IcebornFrame* frame,IcebornHudTimer* out,uint32_t capacity) {
    return sampleEffects(frame,out,capacity,false);
}
uint32_t sampleExtended(const IcebornFrame* frame,IcebornHudTimer* out,uint32_t capacity) {
    return sampleEffects(frame,out,capacity,true);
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
    std::array<uint64_t,ICEBORN_EXTENDED_HUD_CAPACITY> drawnIcons{};
    uint32_t written=0;
    for(uint32_t i=0;i<std::min(count,ICEBORN_EXTENDED_HUD_CAPACITY) && written<capacity;++i) {
        const auto& timer=timers[i];
        const auto& icon=icons[i];
        const float width=icon.right-icon.left;
        if(timer.state!=ICEBORN_TIMER_ACTIVE || !seconds(timer.remaining) || !seconds(timer.duration) ||
           timer.anchor>ICEBORN_SECOND_MANTLE_SLOT || !icon.instance ||
           !std::isfinite(width) || width<=0 || !std::isfinite(icon.top) ||
           !std::isfinite(icon.bottom) || icon.bottom<=icon.top)continue;

        const auto stacked=std::count(drawnIcons.begin(),drawnIcons.begin()+written,icon.instance);
        const float top=icon.top-static_cast<float>(stacked+1)*(height+gap);
        drawnIcons[written]=icon.instance;
        const auto fill=width*std::min(1.0f,timer.remaining/timer.duration);
        out[written++]={icon.left,top,width,height,fill,timer.remaining<=10.0f};
    }
    return written;
}

constexpr IcebornTimerModule module{sizeof(IcebornTimerModule),ICEBORN_TIMER_ABI,200,sample};
uint32_t layoutLegacy(const IcebornHudTimer* timers,const IcebornHudIconBounds* icons,uint32_t count,
                      float scale,IcebornHudBar* out,uint32_t capacity) {
    return layout(timers,icons,std::min(count,ICEBORN_MAX_HUD_TIMERS),scale,out,capacity);
}
constexpr IcebornHudTimerModule hudModule{sizeof(IcebornHudTimerModule),ICEBORN_HUD_TIMER_ABI,200,sampleHud,layoutLegacy};
constexpr IcebornHudTimerModule extendedModule{sizeof(IcebornHudTimerModule),ICEBORN_EXTENDED_HUD_ABI,200,sampleExtended,layout};
}

extern "C" __declspec(dllexport) const IcebornTimerModule* IcebornQueryTimerModule(uint32_t abi) {
    return abi==ICEBORN_TIMER_ABI?&module:nullptr;
}

extern "C" __declspec(dllexport) const IcebornHudTimerModule* IcebornQueryHudTimerModule(uint32_t abi) {
    if(abi==ICEBORN_EXTENDED_HUD_ABI)return &extendedModule;
    return abi==ICEBORN_HUD_TIMER_ABI?&hudModule:nullptr;
}
