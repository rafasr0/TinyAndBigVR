#pragma once
#include "common.hpp"
#include "language.hpp"
#include "visual.hpp"
#include <map>

// A stationary, metre-scale test range. Everything (including the text)
// lives in world space so that the desktop mirror and the two eyes use
// the same geometry. All shapes are procedural, fonts come from Windows.
namespace range {
using namespace vr;
constexpr float farClip=550.f;
constexpr float plane=-2.6f;
constexpr unsigned ink=0x142c39, paper=0xfff1ca, amber=0xffae48, teal=0x47e9e6, red=0xff7357, green=0xaff9a4;
inline void paint(unsigned c) {glColor3ub(c>>16,c>>8,c);}
inline void vertex(Vec p) {glVertex3f(p.x,p.y,p.z);}
inline void rect(float x,float y,float z,float width,float height,unsigned tint) {
    paint(tint);
    glBegin(GL_QUADS);
    glVertex3f(x-width/2,y-height/2,z);glVertex3f(x+width/2,y-height/2,z);
    glVertex3f(x+width/2,y+height/2,z);glVertex3f(x-width/2,y+height/2,z);
    glEnd();
}
inline void arc(float x,float y,float z,float inner,float outer,unsigned tint,float a=0,float b=2*pi) {
    paint(tint);
    glBegin(GL_QUAD_STRIP);
    for(int i=0;i<=64;i++){
        float angle=a+(b-a)*i/64.f,c=std::cos(angle),s=std::sin(angle);
        glVertex3f(x+inner*c,y+inner*s,z);glVertex3f(x+outer*c,y+outer*s,z);
    }
    glEnd();
}

struct Labels {
    struct Texture {GLuint id{};float ratio{};};
    std::map<std::wstring,Texture> words;
    HDC dc=CreateCompatibleDC(nullptr);
    HFONT font=CreateFontW(-94,0,0,0,FW_BOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,
                           CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH,L"Segoe UI");
    HGDIOBJ prior{};
    Labels(){
        if(!dc || !font)throw std::runtime_error("Fonte do teste indisponivel");
        prior=SelectObject(dc,font);
        SetBkColor(dc,0);SetTextColor(dc,0xffffff);
    }
    ~Labels(){
        for(auto& [text,tex]:words)glDeleteTextures(1,&tex.id);
        SelectObject(dc,prior);DeleteObject(font);DeleteDC(dc);
    }
    Texture upload(const std::wstring& text) {
        SIZE ext{};
        if(!GetTextExtentPoint32W(dc,text.c_str(),int(text.size()),&ext))throw std::runtime_error("Texto indisponivel");
        const int width=(ext.cx+11)&~3, height=ext.cy+4;
        BITMAPINFO bi{};
        auto& hdr=bi.bmiHeader;
        hdr.biSize=sizeof hdr;hdr.biWidth=width;hdr.biHeight=-height;
        hdr.biPlanes=1;hdr.biBitCount=32;hdr.biCompression=BI_RGB;
        void* bitmap=nullptr;
        HBITMAP dib=CreateDIBSection(dc,&bi,DIB_RGB_COLORS,&bitmap,nullptr,0);
        if(!dib || !bitmap)throw std::runtime_error("Textura indisponivel");
        HGDIOBJ old=SelectObject(dc,dib);
        std::memset(bitmap,0,width*height*4);
        TextOutW(dc,4,2,text.c_str(),int(text.size()));
        GdiFlush();
        std::vector<unsigned char> alpha(width*height);
        for(int i=0;i<width*height;i++)alpha[i]=static_cast<unsigned char*>(bitmap)[i*4+1];
        SelectObject(dc,old);DeleteObject(dib);
        Texture t{};
        t.ratio=float(width)/height;
        glGenTextures(1,&t.id);glBindTexture(GL_TEXTURE_2D,t.id);
        glTexImage2D(GL_TEXTURE_2D,0,GL_ALPHA8,width,height,0,GL_ALPHA,GL_UNSIGNED_BYTE,alpha.data());
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
        glproc<PFNGLGENERATEMIPMAPPROC>("glGenerateMipmap")(GL_TEXTURE_2D);
        return t;
    }
    void operator()(const wchar_t* text,float x,float y,float z,float h,unsigned c) {
        auto [it,fresh]=words.try_emplace(text);
        if(fresh)it->second=upload(it->first);
        const auto& texture=it->second;
        float r=.5f*h*texture.ratio;
        glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,texture.id);
        glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);glDepthMask(GL_FALSE);
        paint(c);
        glBegin(GL_QUADS);
        glTexCoord2f(0,1);glVertex3f(x-r,y-.5f*h,z);
        glTexCoord2f(1,1);glVertex3f(x+r,y-.5f*h,z);
        glTexCoord2f(1,0);glVertex3f(x+r,y+.5f*h,z);
        glTexCoord2f(0,0);glVertex3f(x-r,y+.5f*h,z);
        glEnd();
        glDepthMask(GL_TRUE);glDisable(GL_TEXTURE_2D);glDisable(GL_BLEND);
    }
};

// A faceted sandstone stack. Its horizontal strata and stepped caps make
// distant scenery readable during small lateral movements of the head.
inline void mesa(float x,float z,float top,float w,float d,int seed,bool distant) {
    constexpr int sides=9;
    constexpr float levels[]={0,.21f,.44f,.46f,.66f,.94f,.95f,1};
    constexpr float radii[]={1.46f,1.08f,.98f,.98f,.88f,.78f,.84f,.81f};
    for(int j=0;j<7;j++){
        glBegin(GL_QUADS);
        for(int i=0;i<sides;i++) {
            float a=2*pi*i/sides+seed*.39f,b=a+2*pi/sides;
            auto at=[&](float angle,int layer) {
                float r=radii[layer]*(1.f+.07f*std::cos(angle*3+seed));
                return Vec{x+r*w*std::cos(angle),-19.f+(top+19)*levels[layer],z+r*d*std::sin(angle)};
            };
            float light=std::cos((a+b)*.5f+.42f);
            unsigned c=light>.33f?0xe59553:light>-.12f?0xc7693d:light>-.83f?0x99433a:0x64343b;
            if(j==0 || j==2 || j==5)c=light>0?0xbd613d:0x71363b;
            if(j==6)c=light>0?0xffc476:0xd67645;
            if(distant)c=light>.1f?0xf1b884:light>-.52f?0xd88c65:0xc47258;
            paint(c);
            vertex(at(a,j));vertex(at(b,j));vertex(at(b,j+1));vertex(at(a,j+1));
        }
        glEnd();
    }
}
inline void landscape(){
    auto at=[](float angle,float distance,float y) {
        return Vec{distance*std::sin(angle),y,-distance*std::cos(angle)};
    };
    glBegin(GL_QUAD_STRIP);
    for(int i=0;i<=128;i++){
        float a=2*pi*i/128;
        paint(0xffdfac);vertex(at(a,244,-18));
        paint(0x197b9f);vertex(at(a,244,216));
    }
    glEnd();
    arc(104,87,-151,0,19,0xffecac);
    arc(104,87,-150,0,16,0xfffccf);
    for(int i=0;i<12;i++){
        float x=float((i*83)%337-168),y=float(29+(i*43)%87);
        rect(x,y,-165,26+i%4*9.f,1.13f,0xffebbb);
        rect(x+8,y+1,-165,18+i%5*3.f,1.6f,0xffebbb);
        rect(x-9,y-2.6f,-165,12,.66f,0xffebbb);
    }
    for(int i=0;i<40;i++){
        Vec p=at(2*pi*i/40,114,0);
        mesa(p.x,p.z,9.f+(i*17)%32,16,12,i,true);
    }
    for(int i=2;i<=21;i++){
        Vec p=at(2*pi*i/23,51,0);
        float h=i==2 || i==21?12.f:9.f+(i*37)%27;
        mesa(p.x,p.z,h,8,7,i,false);
        mesa(p.x*.86f+3,p.z*.86f,h*.77f,4.2f,5,i+5,false);
    }
    mesa(-24,-38,14,6,5,3,false);
    mesa(-31,-39,22,3,6,5,false);
    mesa(-14,-45,7,5,4,2,false);
    mesa(30,-47,14,8,4,5,false);
    mesa(18,-35,6,5,4,9,false);
    mesa(22,-40,9,2,3,7,false);
    mesa(32,-30,23,3.4f,4,4,false);
    glBegin(GL_QUADS);
    auto floor=[](float x,float z,float y,float w,float d,unsigned color){
        paint(color);
        glVertex3f(x,y,z);glVertex3f(x+w,y,z);glVertex3f(x+w,y,z+d);glVertex3f(x,y,z+d);
    };
    floor(-200,-200,-13,400,400,0xc97846);
    floor(-6,-6,-.004f,12,12,ink);
    for(int i=-6;i<6;i++)for(int j=-6;j<6;j++)
        floor(i+.006f,j+.006f,0,.988f,.988f,(i+j)&1?0x324954:0x354f58);
    for(float x:{-1.42f,1.42f}){
        floor(x-.060f,-6,.003f,.12f,12,ink);
        for(int i=-6;i<6;i++)floor(x-.014f,i+.06f,.005f,.028f,.88f,x<0?amber:teal);
    }
    floor(-1.42f,-2.88f,.005f,2.84f,.58f,ink);
    floor(-1.40f,-2.32f,.006f,2.8f,.025f,paper);
    glEnd();
    glBegin(GL_QUAD_STRIP);
    for(int i=0;i<=96;i++){
        float a=2*pi*i/96;
        paint(0xe3c698);vertex(at(a,1.08f,.003f));vertex(at(a,1.10f,.003f));
    }
    glEnd();
}

struct Scene {
    Language tr;
    Labels text;
    bool pointed[2]{};
    void aim(Rig& r) {
        for(int i=0;i<2;i++) {
            pointed[i]=false;
            if(!r.tracked[i])continue;
            Pose ray=i && r.pad.tool==Tool::Laser?r.pad.ray:r.aim[i];
            Vec d=ray.q.forward();
            if(d.z>-.01f)continue;
            float t=(plane+.04f-ray.p.z)/d.z;
            if(t<.2f || t>12)continue;
            Vec p=ray.p+d*t;
            if(std::abs(p.x)>1.6f || p.y<.36f || p.y>2.68f)continue;
            r.hits[i]={p,Z,true,false};
            pointed[i]=(p-Vec{i?.67f:-.67f,1.52f,plane+.04f}).length()<.31f;
        }
    }
    void target(const Rig& r,int side,const bool tools[3]) {
        float x=side?.67f:-.67f, y=1.52f;
        bool rocket=side && (r.pad.rocketMode || r.pad.tool==Tool::Rocket);
        bool pressed=side?(r.pad.tool==Tool::Rocket || r.pad.tool==Tool::Laser):r.pad.tool==Tool::Rope;
        unsigned accent=side?(rocket?red:teal):amber;
        bool done=side?(rocket?tools[2]:tools[0]):tools[1];
        rect(x,y-.72f,plane-.12f,.10f,1.6f,ink);
        rect(x,y-.74f,plane-.10f,.024f,1.5f,accent);
        rect(x,1.525f,plane-.16f,1.29f,.061f,ink);
        arc(x,y,plane-.08f,0,.34f,ink);
        arc(x,y,plane-.05f,.296f,.313f,accent);
        arc(x,y,plane-.02f,.221f,.226f,0x51707a);
        arc(x,y,plane-.02f,.092f,.097f,0x51707a);
        for(int i=0;i<12;i++){
            float a=2*pi*i/12;
            arc(x,y,plane,.259f,.283f,pointed[side]?paper:0x769099,a-.012f,a+.012f);
        }
        arc(x,y,plane+.006f,0,pressed?.078f:.044f,pressed?paper:pointed[side]?accent:0x46626a);
        if(pressed)arc(x,y,plane+.008f,.146f,.166f,accent);
        rect(x,2.032f,plane,1.064f,.268f,ink);
        rect(x,2.161f,plane+.002f,1.064f,.014f,accent);
        auto title=side?(rocket?tr(L"ROCKET",L"FOGUETE"):L"LASER"):tr(L"HOOK",L"GANCHO");
        text(title,x,2.078f,plane+.01f,.127f,accent);
        auto label=!r.tracked[side]?tr(L"Tracking lost",L"Sem rastreamento"):
                   done?tr(L"Input received",L"Comando recebido"):
                   side?tr(L"Right trigger",L"Gatilho direito"):tr(L"Left trigger",L"Gatilho esquerdo");
        text(label,x,1.966f,plane+.01f,.104f,done && r.tracked[side]?green:paper);
    }
    void draw(const Rig& r,int eye,const bool tools[3]){
        glEnable(GL_DEPTH_TEST);glDepthFunc(GL_LEQUAL);glDepthMask(GL_TRUE);
        glDisable(GL_CULL_FACE);glDisable(GL_LIGHTING);glDisable(GL_DITHER);
        glClearColor(25.f/255,123.f/255,159.f/255,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
        glMatrixMode(GL_PROJECTION);glLoadIdentity();
        double edge=nearPlane*r.projection[eye].tangent;
        glFrustum(-edge,edge,-edge,edge,nearPlane,farClip);
        const auto& v=r.eyes[eye];
        Vec a=v.q.right(),b=v.q.up(),c=v.q.forward()*-1;
        float mat[]={a.x,b.x,c.x,0,a.y,b.y,c.y,0,a.z,b.z,c.z,0,-a.dot(v.p),-b.dot(v.p),-c.dot(v.p),1};
        glMatrixMode(GL_MODELVIEW);glLoadMatrixf(mat);
        landscape();
        // Labels stay above hand level, including when the user points at
        // the centre of both targets. Height and spacing are in metres.
        bool done=tools[0] && tools[1] && tools[2];
        for(float x:{-1.34f,1.34f}){
            rect(x,1.47f,plane-.31f,.12f,2.94f,ink);
            rect(x,1.47f,plane-.29f,.02f,2.90f,x<0?amber:teal);
            for(float h:{.10f,.28f,1.19f,1.45f,1.71f,1.97f,2.25f})
                rect(x,h,plane-.26f,.117f,.024f,0x718084);
            rect(x,.06f,plane-.24f,.20f,.12f,ink);
        }
        rect(0,2.73f,plane-.16f,2.99f,.51f,ink);
        rect(0,2.977f,plane-.12f,2.99f,.016f,done?green:paper);
        text(L"T I N Y   A N D   B I G    /    V R",0,2.845f,plane-.10f,.104f,done?green:amber);
        text(done?tr(L"All three inputs received",L"Três comandos recebidos"):tr(L"Controller check",L"Teste dos controles"),
             0,2.635f,plane-.1f,.205f,paper);
        target(r,0,tools);target(r,1,tools);
        rect(0,1.46f,plane-.015f,.078f,1.04f,ink);
        for(int i=0;i<=10;i++)rect(0,.96f+.1f*i,plane+.006f,i%5?.028f:.069f,.009f,paper);
        rect(0,1.46f,plane+.008f,.237f,.141f,ink);
        text(L"1 m",0,1.46f,plane+.01f,.112f,paper);
        rect(0,2.327f,plane,2.8f,.201f,ink);
        for(float x:{-.464f,.464f})rect(x,2.327f,plane+.004f,.006f,.117f,0x708b8f);
        text(tools[2]?tr(L"Rocket OK",L"Foguete OK"):tr(L"B   Rocket",L"B   Foguete"),-.912f,2.327f,plane+.007f,.133f,tools[2]?green:paper);
        text(tr(L"X   Recenter",L"X   Centralizar"),0,2.327f,plane+.007f,.133f,paper);
        text(tr(L"Y   Quit  (1.6 s)",L"Y   Sair  (1,6 s)"),.912f,2.327f,plane+.007f,.133f,paper);
    }
};
}
