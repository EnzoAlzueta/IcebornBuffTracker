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
    assert(bars[0].left==55.0f && bars[0].top==91.0f && bars[0].fill==10.0f);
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
    frame.state=3;
    assert(hud->sample(&frame,rows.data(),4)==0);
}
