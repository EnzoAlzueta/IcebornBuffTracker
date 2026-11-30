#include "../src/module.cpp"

#include <cassert>
#include <cstring>
#include <map>
#include <vector>

namespace {
using Memory = std::map<uint64_t,std::vector<unsigned char>>;

template<class T> void put(Memory& memory,uint64_t address,const T& value) {
    auto& bytes=memory[address];
    bytes.resize(sizeof(value));
    std::memcpy(bytes.data(),&value,sizeof(value));
}

int32_t readMemory(void* context,uint64_t address,void* out,uint32_t size) {
    const auto& memory=*static_cast<const Memory*>(context);
    const auto it=memory.find(address);
    if(it==memory.end() || it->second.size()!=size)return 0;
    std::memcpy(out,it->second.data(),size);
    return 1;
}
}

int main() {
    constexpr uint64_t image=0x10000000, actor=0x21000000, effects=0x22000000;
    constexpr uint64_t playerPointer=0x23000000, weapon=0x24000000+0x2e8, equipment=0x25000000+0x460;
    Memory memory;
    put(memory,image+playerRoot,playerPointer);
    put(memory,playerPointer+0x50,actor);
    put(memory,actor+0x7d20,effects);
    put(memory,actor+0xc0,uint64_t{0x26000000});
    put(memory,0x26000008,uint64_t{0x27000000});
    put(memory,0x27000078,weapon-0x2e8);
    put(memory,actor+0x80,uint64_t{0x28000000});
    put(memory,0x28000080,uint64_t{0x29000000});
    put(memory,0x29000018,equipment-0x460);
    put(memory,weapon+0x34,std::array<int32_t,2>{3,1});
    std::array<float,toolCount*2> active{},cooldown{};
    active[1]=60;
    active[1+toolCount]=120;
    cooldown[3]=327;
    cooldown[3+toolCount]=360;
    put(memory,equipment+0xa8c,active);
    put(memory,equipment+0x99c,cooldown);
    struct Attack { float remaining; int32_t variant; };
    put(memory,effects+0x6a0,Attack{9,10});
    put(memory,effects+0x6c4,90.0f);

    IcebornFrame frame{sizeof(IcebornFrame),421810,30001,2,1,image,&memory,readMemory};
    const auto* hud=IcebornQueryHudTimerModule(ICEBORN_HUD_TIMER_ABI);
    const auto* legacy=IcebornQueryTimerModule(ICEBORN_TIMER_ABI);
    std::array<IcebornHudTimer,ICEBORN_MAX_HUD_TIMERS> rows{};
    assert(!IcebornQueryHudTimerModule(ICEBORN_TIMER_ABI));
    assert(hud->sample(&frame,rows.data(),4)==4);
    assert(rows[0].anchor==ICEBORN_FIRST_MANTLE_SLOT && rows[0].state==ICEBORN_TIMER_RECHARGING);
    assert(rows[1].anchor==ICEBORN_SECOND_MANTLE_SLOT && rows[1].duration==120.0f);
    assert(rows[2].effect==ICEBORN_MIGHT_SEED && rows[2].remaining==9.0f);
    assert(rows[3].effect==ICEBORN_DEMON_POWDER && rows[3].remaining==90.0f);
    std::array<IcebornTimerRow,ICEBORN_MAX_TIMERS> legacyRows{};
    assert(legacy->sample(&frame,legacyRows.data(),3)==3 && legacyRows[2].effect==ICEBORN_MIGHT_SEED);

    std::array<IcebornHudIconBounds,ICEBORN_MAX_HUD_TIMERS> icons{{
        {1,30,70,50,90}, {2,55,70,75,90}, {3,110,30,130,50}, {3,110,30,130,50},
    }};
    std::array<IcebornHudBar,ICEBORN_MAX_HUD_TIMERS> bars{};
    assert(hud->layout(rows.data(),icons.data(),4,1,bars.data(),4)==3);
    assert(bars[0].left==55.0f && bars[0].top==67.0f && bars[0].fill==10.0f);
    assert(bars[1].top==27.0f && bars[1].fill==1.0f && bars[1].expiring);
    assert(bars[2].top==24.0f && bars[2].fill==10.0f && !bars[2].expiring);

    icons[3]={4,150,30,170,50};
    assert(hud->layout(rows.data(),icons.data(),4,1,bars.data(),4)==3);
    assert(bars[2].left==150.0f && bars[2].top==27.0f);
    icons[3]=icons[2];
    rows[2].remaining=0.0f;
    icons[1].instance=0;
    assert(hud->layout(rows.data(),icons.data(),4,1,bars.data(),4)==1);
    assert(bars[0].top==27.0f && bars[0].fill==10.0f);
    assert(hud->layout(rows.data(),icons.data(),4,1,bars.data(),0)==0);

    put(memory,effects+0x6a0,Attack{0,10});
    assert(hud->sample(&frame,rows.data(),4)==3 && rows[2].effect==ICEBORN_DEMON_POWDER);
    assert(legacy->sample(&frame,legacyRows.data(),3)==2);
    const auto* expanded=IcebornQueryHudTimerModule(ICEBORN_EXTENDED_HUD_ABI);
    std::array<IcebornHudTimer,ICEBORN_EXTENDED_HUD_CAPACITY> all{};
    put(memory,effects+0x6c4,0.f);
    for(int id=0;id<static_cast<int>(toolCount);++id) {
        put(memory,weapon+0x34,std::array<int32_t,2>{id,id});
        active.fill(0);cooldown.fill(0);
        active[id]=42;active[id+toolCount]=60;
        cooldown[id]=120;cooldown[id+toolCount]=120;
        put(memory,equipment+0xa8c,active);put(memory,equipment+0x99c,cooldown);
        const uint32_t expected=id==1?ICEBORN_TEMPORAL:id==3?ICEBORN_ROCKSTEADY:ICEBORN_TOOL_FIRST+id;
        assert(expanded->sample(&frame,all.data(),ICEBORN_EXTENDED_HUD_CAPACITY)==1);
        assert(all[0].effect==expected && all[0].remaining==42 && all[0].duration==60);
        active[id]=0;put(memory,equipment+0xa8c,active);
        assert(expanded->sample(&frame,all.data(),ICEBORN_EXTENDED_HUD_CAPACITY)==1 && all[0].state==ICEBORN_TIMER_RECHARGING);
        cooldown[id]=0;put(memory,equipment+0x99c,cooldown);
        assert(!expanded->sample(&frame,all.data(),ICEBORN_EXTENDED_HUD_CAPACITY));
    }
    put(memory,weapon+0x34,std::array<int32_t,2>{-1,20});
    put(memory,effects+0x6a0,Attack{20,25});
    put(memory,effects+0x6b0,std::array<uint32_t,4>{0x42000000,20,0,1}); // 32.0 seconds.
    for(unsigned offset:{0x690,0x698,0x6c8,0x6ec,0x6f0})put(memory,effects+offset,35.5f);
    assert(expanded->sample(&frame,all.data(),ICEBORN_EXTENDED_HUD_CAPACITY)==7);
    constexpr uint32_t itemIds[]{ICEBORN_MIGHT_PILL,ICEBORN_ADAMANT_PILL,ICEBORN_DASH_JUICE,
        ICEBORN_ASTERA_JERKY,ICEBORN_HARDSHELL_POWDER,ICEBORN_COOL_DRINK,ICEBORN_HOT_DRINK};
    for(size_t i=0;i<std::size(itemIds);++i)assert(all[i].effect==itemIds[i]);
    assert(all[0].duration==20 && all[2].duration==0); // First Dash Juice reading was mid-effect.
    put(memory,effects+0x690,0.f);
    assert(expanded->sample(&frame,all.data(),ICEBORN_EXTENDED_HUD_CAPACITY)==6);
    put(memory,effects+0x690,239.9f);
    assert(expanded->sample(&frame,all.data(),ICEBORN_EXTENDED_HUD_CAPACITY)==7 && all[2].duration==240);
    put(memory,effects+0x690,160.f);
    expanded->sample(&frame,all.data(),ICEBORN_EXTENDED_HUD_CAPACITY);
    assert(all[2].remaining==160 && all[2].duration==240);
    put(memory,effects+0x690,359.9f); // Refresh with an extended duration.
    expanded->sample(&frame,all.data(),ICEBORN_EXTENDED_HUD_CAPACITY);
    assert(all[2].duration==360);
    ++frame.generation;
    expanded->sample(&frame,all.data(),ICEBORN_EXTENDED_HUD_CAPACITY);
    assert(all[2].duration==0);
    put(memory,effects+0x6b0,std::array<uint32_t,4>{0x42000000,20,0,0});
    assert(expanded->sample(&frame,all.data(),2)==2 && all[1].effect==ICEBORN_ADAMANT_SEED);
    assert(!legacy->sample(&frame,legacyRows.data(),3));
    PlayerStatus playerStatus{};
    std::array<float,75> melodies{};
    std::array<float,2> gearStatus{};
    constexpr uint64_t gear=0x31000000;
    put(memory,actor+0x12608,gear);
    put(memory,effects+0x38,melodies);put(memory,effects+firstStatus,playerStatus);
    put(memory,gear+0xfc4,gearStatus);
    assert(!expanded->sample(&frame,all.data(),ICEBORN_EXTENDED_HUD_CAPACITY));
    // Distinct values identify swapped offsets, skipped slots and incorrect source groups.
    for(size_t i=0;i<melodies.size();++i)melodies[i]=float(i+1);
    for(size_t i=0;i<playerStatus.size();++i)playerStatus[i]=float(i+101);
    gearStatus={211.f,212.f};
    put(memory,effects+0x38,melodies);put(memory,effects+firstStatus,playerStatus);put(memory,gear+0xfc4,gearStatus);
    const auto total=expanded->sample(&frame,all.data(),ICEBORN_EXTENDED_HUD_CAPACITY);
    assert(total==ICEBORN_STATUS_COUNT+6); // Five unshared item fields and powder.
    for(unsigned i=0;i<ICEBORN_STATUS_COUNT;++i) {
        const auto& row=all[6+i];
        assert(row.effect==ICEBORN_STATUS_FIRST+i && row.duration==row.remaining);
    }
    assert(all[6].remaining==1 && all[6+46].remaining==58); // Self-improvement and first Palico field.
    assert(all[6+63].remaining==102); // Wiggly Litchi at +0x694.
    assert(all[total-2].remaining==211 && all[total-1].remaining==212);
    assert(expanded->sample(&frame,all.data(),4)==4);
    playerStatus.fill(0.f);melodies.fill(0.f);gearStatus.fill(0.f);
    melodies[(0x6c-0x38)/4]=90; // Unidentified slot.
    playerStatus[(0x788-firstStatus)/4]=100; // Frostcraft gauge.
    put(memory,effects+0x38,melodies);put(memory,effects+firstStatus,playerStatus);put(memory,gear+0xfc4,gearStatus);
    assert(!expanded->sample(&frame,all.data(),ICEBORN_EXTENDED_HUD_CAPACITY));
    frame.state=3;
    assert(hud->sample(&frame,rows.data(),4)==0);
    assert(!expanded->sample(&frame,all.data(),ICEBORN_EXTENDED_HUD_CAPACITY));
}
