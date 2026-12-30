#pragma once
// Common controller-first menu geometry for both Line Up games.
// Rows of adjustable values and specialized setup/results keep their own editors.
namespace lineup_menu {
inline int next(int selected,int count,int dx,int dy,bool repeat) {
    if(count<=0)return 0;
    if(dy){int to=selected+2*dy;return to>=0&&to<count?to:selected;}
    if(dx&&!repeat){int to=selected+dx;return to>=0&&to<count&&to/2==selected/2?to:selected;}
    return selected;
}
template<class Page> inline void cards(const Page& p,int selected,float x,float top,float width,float height,uint32_t ink,uint32_t white,uint32_t accent,uint32_t dim){
    const float gap=12,w=(width-gap)*.5f;
    for(int i=0;i<p.n;i++){
        const float left=x+(i%2)*(w+gap),y=top+(i/2)*(height+gap);
        const bool active=i==selected;
        gfx::rect(left,y,w,height,active?white:rgba(0x26324d,235),-10);
        gfx::rect(left,y,5,height,accent,-7);
        const float size=std::min(34.f,(w-35)/std::max(.1f,gfx::textWidth(1,p.items[i].label)));
        gfx::text(left+20,y+(height-size)*.5f,size,active?ink:white,p.items[i].label);
    }
    if(p.n&&p.items[selected].tip)gfx::text(x,top+((p.n+1)/2)*(height+gap)+6,23,dim,p.items[selected].tip);
}
}
