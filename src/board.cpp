#include "board.hpp"
#include "gl_state.hpp"
#include <initializer_list>
#include <string_view>

namespace vr {
namespace {
using Hue=unsigned;
constexpr Hue ink=0x192832,shadow=0x0c1721,sky=0x55d6cf,marine=0x204753,
              gold=0xffbb42,clay=0xe45c36,white=0xfff4d6,wheat=0xf2dcaa,blue=0x51faf0;
constexpr COLORREF rgb(Hue h){return RGB(h>>16,(h>>8)&255,h&255);}
void tint(Hue c,float a=1){glColor4ub(c>>16,c>>8,c,GLubyte(a*255));}
void vertex(Vec v){glVertex3f(v.x,v.y,v.z);}
void texture(GLuint& name) {
    if(!name)glGenTextures(1,&name);
    glBindTexture(GL_TEXTURE_2D,name);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
}
struct Paper {
    HDC dc=CreateCompatibleDC(nullptr);
    HBITMAP dib{};
    HGDIOBJ old{};
    void* pixels=nullptr;
    int width,height;
    // The canvas is rasterized only when a choice or a value changes.
    // Two samples per axis keep diagonal strokes legible after minification.
    Paper(int w,int h):width(2*w),height(2*h) {
        BITMAPINFO bi{};
        auto& b=bi.bmiHeader;
        b.biSize=sizeof b;b.biWidth=width;b.biHeight=-height;
        b.biPlanes=1;b.biBitCount=32;b.biCompression=BI_RGB;
        dib=CreateDIBSection(dc,&bi,DIB_RGB_COLORS,&pixels,nullptr,0);
        if(!dc || !dib || !pixels){
            if(dib)DeleteObject(dib);
            if(dc)DeleteDC(dc);
            throw std::runtime_error("Painel VR indisponivel");
        }
        old=SelectObject(dc,dib);
        SetBkMode(dc,TRANSPARENT);
        SelectObject(dc,GetStockObject(NULL_PEN));
        SelectObject(dc,GetStockObject(DC_BRUSH));
    }
    ~Paper(){SelectObject(dc,old);DeleteObject(dib);DeleteDC(dc);}
    void fill(Hue h){SetDCBrushColor(dc,rgb(h));}
    void block(int x,int y,int r,int b,Hue h){
        fill(h);Rectangle(dc,x*2,y*2,r*2,b*2);
    }
    void dot(int x,int y,int radius,Hue h) {
        fill(h);Ellipse(dc,2*(x-radius),2*(y-radius),2*(x+radius),2*(y+radius));
    }
    void poly(std::initializer_list<POINT> pts,Hue h){
        POINT p[48];int count=0;
        for(auto v:pts){p[count++]={v.x*2,v.y*2};}
        fill(h);Polygon(dc,p,count);
    }
    void print(std::wstring_view value,int x,int y,int size,Hue color,int maxWidth=0,
               bool middle=false,bool heavy=false) {
        if(value.empty())return;
        auto make=[&](){return CreateFontW(-2*size,0,0,0,heavy?FW_BLACK:FW_BOLD,
              FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,
              ANTIALIASED_QUALITY,DEFAULT_PITCH,heavy?L"Segoe UI Black":L"Segoe UI");};
        auto font=make();
        auto prev=SelectObject(dc,font);
        SIZE ext{};
        const int n=int(value.size());
        GetTextExtentPoint32W(dc,value.data(),n,&ext);
        if(maxWidth && ext.cx>maxWidth*2) {
            size=std::max(1,size*maxWidth*2/int(ext.cx));
            SelectObject(dc,prev);DeleteObject(font);
            font=make();SelectObject(dc,font);
            GetTextExtentPoint32W(dc,value.data(),n,&ext);
        }
        SetTextColor(dc,rgb(color));
        TextOutW(dc,x*2-(middle?ext.cx/2:0),y*2-ext.cy/2,value.data(),n);
        SelectObject(dc,prev);DeleteObject(font);
    }
    void send(GLuint& name) {
        GdiFlush();texture(name);
        glPushClientAttrib(GL_CLIENT_PIXEL_STORE_BIT);
        glPixelStorei(GL_UNPACK_ROW_LENGTH,0);
        glPixelStorei(GL_UNPACK_SKIP_ROWS,0);
        glPixelStorei(GL_UNPACK_SKIP_PIXELS,0);
        glPixelStorei(GL_UNPACK_ALIGNMENT,4);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGB8,width,height,0,GL_BGRA,GL_UNSIGNED_BYTE,pixels);
        glPopClientAttrib();
        glproc<PFNGLGENERATEMIPMAPPROC>("glGenerateMipmap")(GL_TEXTURE_2D);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
    }
};

// Original postcard silhouettes for the menu. All text and artwork stay
// on one physical surface. The pointer and the hands are independent rays.
void postcard(Paper& g,int group) {
    g.block(671,152,1153,409,ink);
    g.block(679,160,1145,401,group==2?0xb9dd64:group==3?clay:sky);
    g.dot(1005,266,82,white);g.dot(1005,266,72,gold);
    for(int j=0;j<8;j++){
        int dx=j*13;
        for(int i=0;i<12-j;i++)g.dot(692+13*i+(j%2)*6,174+dx,4-j/3,group==2?0x94b652:0x40bdb9);
    }
    g.poly({{700,261},{761,252},{781,226},{844,230},{853,246},{930,253},{761,261}},white);
    g.poly({{932,279},{1052,266},{1077,250},{1102,254},{1114,265},{1145,268},{1145,274}},white);
    if(group==2) {
        for(int i=0;i<10;i++){
            int j=i%5;
            int x=685+92*j,y=341-j*25;
            if(i>4){y+=25;x+=26;}
            g.block(x,y,x+63,y+60,ink);
            g.block(x+6,y+6,x+56,y+52,i<5?0x73923a:0x435b32);
            g.block(x+12,y+11,x+51,y+24,0xccec67);
        }
        g.block(1093,182,1100,262,ink);
        g.poly({{1100,182},{1138,197},{1100,212}},clay);
        g.block(679,390,1145,401,ink);
    } else {
        g.poly({{679,328},{767,288},{825,306},{868,281},{1010,323},{1145,287},{1145,401},{679,401}},0xf49d4d);
        g.poly({{700,383},{912,214},{1108,384}},ink);
        g.poly({{724,371},{912,226},{900,371}},0xffda77);
        g.poly({{914,227},{1091,376},{900,371}},0xbd5835);
        for(int j=0;j<5;j++){
            int y=263+j*19;
            g.poly({{875-j*24,y},{906,y},{906,y+5},{865-j*24,y+6}},0xdb8a3e);
        }
        g.poly({{679,281},{703,281},{704,288},{746,285},{749,300},{736,303},{760,347},
                {842,360},{912,377},{1019,348},{1096,329},{1101,306},{1145,301},{1145,401},{679,401}},ink);
        g.poly({{679,301},{731,300},{694,313},{686,341},{679,343}},clay);
        g.poly({{1052,355},{1104,336},{1109,318},{1145,314},{1145,325},{1118,326},{1111,343}},clay);
        g.poly({{866,401},{974,368},{934,401}},gold);
    }
}
const wchar_t* headingFor(Page page) {
    switch(page) {
        case Page::Home:return L"TINY & BIG";
        case Page::Pause:return L"PAUSA";
        case Page::Campaign:return L"FASES";
        case Page::Retro:return L"DESAFIOS RETRÔ";
        case Page::Films:return L"GRANDE TELA";
        case Page::Help:return L"CONTROLES";
        case Page::Tools:return L"FERRAMENTAS";
        case Page::Settings:return L"AJUSTES";
        case Page::Confirm:return L"SAIR DO JOGO?";
        default:return L"CARREGANDO";
    }
}
struct Copy {
    std::wstring head,line1,line2;
};
Copy description(const Panel& m,const Row& row) {
    if(row.target) {
        auto& e=m.entry(row.target);
        if(row.choice==Choice::Replay)return {e.title,L"Recomece a fase",L"desde o início."};
        return {e.title,e.line1,e.line2};
    }
    switch(row.choice) {
        case Choice::Resume:return {m.entry(m.active).title,L"Continue de onde",L"você parou."};
        case Choice::Checkpoint:return {L"Tentar de novo",L"Volte ao último",L"ponto de controle."};
        case Choice::Campaign:return {L"Campanha",L"Escolha uma das",L"seis fases."};
        case Choice::Retro:return {L"Sete desafios",L"Supere os blocos",L"e pegue a cueca."};
        case Choice::Films:return {L"Sessão de cinema",L"Veja a abertura",L"ou o epílogo."};
        case Choice::Home:return {L"Menu inicial",L"A partida fica",L"em pausa."};
        case Choice::Controls:return {L"Controles Touch",L"Veja como andar",L"e usar as ferramentas."};
        case Choice::Settings:return {L"Conforto",L"Ajuste o giro, a escala",L"e a altura dos olhos."};
        case Choice::Story:return {L"Cenas de entrada",L"As cenas aparecem",L"em uma tela fixa."};
        case Choice::Turn:return {L"Giro em passos",L"Use o analógico",L"direito para girar."};
        case Choice::Scale:return {L"Tamanho do mundo",L"Um valor menor deixa",L"o cenário maior."};
        case Choice::Height:return {L"Altura dos olhos",L"Um valor maior",L"eleva a câmera."};
        case Choice::Defaults:return {L"Padrões",L"Giro 30°  •  Escala 0,64",L"Altura 0,35"};
        case Choice::Radio:case Choice::NextSong:return {L"Rádio",L"Toque as fitas que",L"você já encontrou."};
        case Choice::Skip:return {L"Pular cena",L"Avance até o final",L"desta exibição."};
        case Choice::Close:case Choice::Confirm:return {L"Encerrar sessão",L"O trecho sem salvar",L"será perdido."};
        default:return {L"Voltar",L"Retorne à tela",L"anterior."};
    }
}

void guide(Paper& g,bool tools) {
    struct Tip {const wchar_t* label;const wchar_t* detail;};
    const Tip move[]={{L"Analógico esquerdo",L"Andar conforme o olhar"},
                      {L"Analógico direito",L"Girar por etapas"},
                      {L"A  /  X",L"Pular  /  Recentralizar"},
                      {L"Dois analógicos",L"Pressione 0,7 s para voltar"},
                      {L"Y",L"Toque para pausar"},
                      {L"Y por 1,6 s",L"Encerrar a sessão"}};
    const Tip act[]={{L"Laser  •  Gatilho D",L"Mire e segure o gatilho."},
                     {L"Linha de corte",L"Mova a mão e solte."},
                     {L"Gancho  •  Gatilho E",L"Segure até prender."},
                     {L"Puxar",L"Recue a mão ou ande."},
                     {L"Foguete  •  B",L"Toque para fixar."},
                     {L"Empuxo",L"Segure B após a chegada."}};
    auto data=tools?act:move;
    g.block(671,152,1153,724,ink);
    for(int j=0;j<6;j++){
        int y=198+92*j;
        g.print(data[j].label,695,y-11,32,sky,432,false,true);
        g.print(data[j].detail,695,y+26,30,white,432);
        if(j<5)g.block(695,y+51,1124,y+53,marine);
    }
}
void quad(Pose view,Pose base,float width,float height,float offset,GLuint name,Hue h,float a,bool flip=false) {
    Vec pos=base.p+base.q.forward()*offset;
    Vec x=base.q.right()*(.5f*width),y=base.q.up()*(.5f*height);
    auto v=[&](float u,float t,Vec p) {
        glTexCoord2f(u,flip?1-t:t);
        vertex(view.q.inverse().rotate(p-view.p));
    };
    if(name){glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,name);}
    tint(h,a);
    glBegin(GL_QUADS);
    v(0,1,pos-x-y);v(1,1,pos+x-y);v(1,0,pos+x+y);v(0,0,pos-x+y);
    glEnd();
    if(name)glDisable(GL_TEXTURE_2D);
}
void shade(float a,Hue color) {
    tint(color,a);glBegin(GL_QUADS);
    glVertex3f(-40,-40,-1);glVertex3f(40,-40,-1);
    glVertex3f(40,40,-1);glVertex3f(-40,40,-1);
    glEnd();
}
void ray(const Panel& m,const Tracking& t,int i,Pose view) {
    auto& p=m.pointer[i];
    if(!p.visible || !t.hands[i].tracked)return;
    Vec origin=t.hands[i].aim.p;
    Vec delta=p.point-origin;
    if(delta.length()<=.02f)return;
    Vec a=view.q.inverse().rotate(origin-view.p),b=view.q.inverse().rotate(p.point-view.p);
    Vec n=a.cross(b).unit();
    Hue h=i?blue:gold;
    bool lit=p.hit>=0 && !m.stick;
    glBegin(GL_QUADS);
    for(int k=0;k<2;k++){
        Vec w=n*(k?.0025f:.005f);
        tint(k?h:shadow,k?(lit?.92f:.45f):.68f);
        vertex(a-w);vertex(a+w);vertex(b+w);vertex(b-w);
    }
    glEnd();
    if(p.x<0 || p.x>1200 || p.y<0 || p.y>800)return;
    for(int k=0;k<3;k++){
        tint(k==0?ink:k==1?h:white);
        float r=(lit?.029f:.021f)*(k==0?1.f:k==1?.74f:.35f);
        glBegin(GL_TRIANGLE_FAN);vertex(b);
        for(int j=0;j<=36;j++){
            float a=j*2*pi/36;
            Vec d=m.plane.q.rotate({r*std::cos(a),r*std::sin(a),0});
            vertex(b+view.q.inverse().rotate(d));
        }
        glEnd();
    }
}
}
void Board::paintMenu(const Panel& m){
    Paper g(1200,800);
    g.block(0,0,1200,800,shadow);g.block(10,10,1190,790,wheat);
    g.poly({{19,23},{1166,18},{1180,672},{32,752}},white);
    for(int j=0;j<12;j++)
        g.poly({{740+18*j,43},{750+18*j,43},{723+18*j,110},{713+18*j,110}},wheat);
    g.block(49,128,1151,135,ink);
    g.print(headingFor(loading?Page::Game:m.page),55,82,80,ink,650,false,true);
    g.poly({{962,42},{1162,42},{1136,113},{937,113}},ink);
    g.poly({{954,38},{1154,38},{1128,107},{929,107}},clay);
    g.print(L"VR",1041,71,55,white,152,true,true);
    for(int j=0;j<3;j++){g.dot(29,27+366*j,6,ink);g.dot(1171,27+366*j,6,ink);}
    if(loading){
        postcard(g,m.valid(m.target)?m.entry(m.target).group:1);
        g.print(m.valid(m.target)?m.entry(m.target).title:L"Menu inicial",61,299,53,ink,555,false,true);
        g.print(L"Preparando o cenário…",61,370,36,marine,563);
        for(int j=0;j<20;j++)g.poly({{60+54*j,527},{100+54*j,527},{85+54*j,574},{45+54*j,574}},j<6?clay:ink);
        g.send(menu);return;
    }
    for(int i=0;i<int(m.rows.size());i++){
        auto& row=m.rows[i];
        int y=int(Panel::rowY(i));
        bool hot=m.selected==i;
        if(hot){
            g.poly({{50,y-30},{644,y-33},{636,y+34},{57,y+35}},ink);
            g.poly({{48,y-33},{638,y-32},{630,y+27},{51,y+30}},gold);
            g.poly({{594,y-20},{611,y-1},{594,y+19},{608,y+19},{626,y-1},{608,y-20}},ink);
        } else {
            g.block(52,y-30,639,y+30,ink);
        }
        bool index=m.page==Page::Campaign || m.page==Page::Retro;
        int x=78;
        Hue color=hot?ink:white;
        if(index && row.target) {
            g.print(L"0"+std::to_wstring(i+1),96,y-1,28,hot?marine:sky,54,true,true);
            g.block(133,y-19,136,y+19,hot?marine:0x45717b);x=157;
        }
        g.print(row.label,x,y-2,38,color,583-x,false,hot);
    }
    if(m.page==Page::Help || m.page==Page::Tools){
        guide(g,m.page==Page::Tools);
        bool tools=m.page==Page::Tools;
        g.print(tools?L"UMA DE CADA VEZ":L"PARA NAVEGAR",66,430,38,ink,541,false,true);
        g.print(tools?L"Solte uma ferramenta":L"Aponte e use o gatilho",66,495,35,ink,542);
        g.print(tools?L"antes de usar a outra.":L"ou use o analógico e A.",66,543,35,ink,542);
        g.print(tools?L"Novos itens ao jogar.":L"B volta uma tela.",66,629,35,marine,542);
    } else {
        auto& row=m.rows.at(m.selected);
        int group=m.valid(row.target)?m.entry(row.target).group:
                  row.choice==Choice::Retro?2:row.choice==Choice::Films?3:m.entry(m.active).group;
        postcard(g,group);
        auto info=description(m,row);
        g.block(671,420,1153,724,ink);
        g.block(699,450,800,462,group==2?sky:gold);
        g.print(info.head,697,518,41,group==2?sky:gold,421,false,true);
        g.print(info.line1,697,602,35,white,427);
        g.print(info.line2,697,650,35,white,427);
    }
    g.block(46,739,1153,782,ink);
    g.print(L"Gatilho ou A   •   Escolher",66,759,28,white,402);
    g.print(m.page==Page::Home?L"X   •   Centralizar":L"B   •   Voltar",585,759,28,sky,274,true);
    g.print(m.hasGame?L"Y   •   Retomar":L"Y  1,6 s   •   Sair",971,759,28,white,316,true);
    g.send(menu);
}
void Board::paintHint(const Entry& e,int mask) {
    std::wstring line=e.line1+L" "+e.line2;
    if(message==2)line=L"Gatilho esquerdo   •   Prenda o gancho e puxe.";
    if(message==1)line=L"Gatilho direito   •   Mire, mova a mão e solte.";
    if(message==4)line=L"B   •   Toque para fixar. Segure para dar empuxo.";
    if(message==8)line=L"Y   •   Menu e controles";
    Paper g(1000,88);
    g.block(0,0,1000,88,shadow);g.block(7,7,20,81,mask?sky:gold);
    g.print(line,511,44,40,white,933,true);
    g.send(hint);
}
void Board::paintCaption(){
    const auto lines=Caption::wrap(speech.words,51);
    const int width=1216,height=68+50*int(lines.size());
    Paper g(width,height);
    const Hue accent=speech.speaker==L"radio"?sky:speech.speaker==L"big"?0xff815a:gold;
    const wchar_t* name=speech.speaker==L"radio"?L"RÁDIO":speech.speaker==L"big"?L"BIG":
                        speech.speaker==L"robot"?L"ROBÔ":L"TINY";
    g.block(0,0,width,height,shadow);
    g.block(0,0,12,height,accent);
    g.print(name,41,29,32,accent,215,false,true);
    if(speech.prompt()){
        g.dot(969,30,21,gold);g.print(L"A",969,29,28,ink,31,true,true);
        g.print(L"Continuar",1009,29,32,white,180);
    }
    int y=77;
    for(const auto& line:lines) {
        g.print(line,42,y,43,white,width-72);
        y+=50;
    }
    g.send(subtitle);
    captionRatio=float(height)/width;
    speech.dirty=false;
}
void Board::captureFilm(){
    GLint viewport[4];glGetIntegerv(GL_VIEWPORT,viewport);
    auto [x,y,w,h]=viewport;
    if(w<=0 || h<=0)throw std::runtime_error("Tela sem imagem");
    RenderState state(1,30);
    texture(movie);
    if(w!=movieW || h!=movieH){
        movieW=w;movieH=h;
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGB8,w,h,0,GL_RGB,GL_UNSIGNED_BYTE,nullptr);
        note("film framebuffer=%dx%d",w,h);
    }
    glCopyTexSubImage2D(GL_TEXTURE_2D,0,0,0,x,y,w,h);
}
void Board::draw(const Panel& m,const Tracking& t,int eye,bool cinema,int available,uint64_t now) {
    if(!cinema && !m.open() && !m.target && !speech.active && now>=hiddenAt)return;
    constexpr Hue full=0xffffff;
    auto view=t.eyes[eye].pose;
    RenderState state(Projection::from(t.eyes[eye].fov).tangent,50);
    glDisable(GL_DEPTH_TEST);glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    if(cinema){
        shade(1,shadow);
        quad(view,screen,4.10f,2.10f,.014f,0,marine,1);
        quad(view,screen,4.065f,2.065f,.006f,0,ink,1);
        if(movie)quad(view,screen,4,2,0,movie,full,1,true);
    }
    if(m.open() || m.target) {
        shade(.46f,shadow);
        if(priorPage!=m.page || priorRow!=m.selected || priorLevel!=m.active ||
           loading!=bool(m.target) || (m.changed && !eye) || !menu){
            loading=m.target!=0;
            paintMenu(m);
            priorPage=m.page;priorRow=m.selected;priorLevel=m.active;
        }
        quad(view,m.plane,2.4f,1.6f,0,menu,full,1);
        if(!loading)for(int i=0;i<2;i++)ray(m,t,i,view);
    } else if(speech.active) {
        if(speech.dirty || !subtitle)paintCaption();
        float width=cinema?3.72f:2.48f;
        float height=width*captionRatio;
        if(cinema){
            subtitlePose=screen;
            subtitlePose.p=screen.p-Y*(1.065f+height*.5f);
        } else if(!speech.anchored) {
            subtitlePose=horizon(t,2.2f,.54f+height*.5f);
            speech.anchored=true;
        }
        float alpha=speech.prompt()?1.f:std::min(1.f,float(speech.remaining)/250);
        quad(view,subtitlePose,width,height,0,subtitle,full,alpha);
    } else if(!cinema && now<hiddenAt){
        if(priorMask!=available || priorMessage!=message || !hint){
            paintHint(m.entry(m.active),available);
            priorMask=available;priorMessage=message;
        }
        float a=std::min(1.f,float(hiddenAt-now)/450);
        quad(view,caption,2.0f,.176f,0,hint,full,a);
    }
}
void Board::release(){
    if(wglGetCurrentContext()){
        GLuint ids[]={menu,movie,hint,subtitle};
        glDeleteTextures(4,ids);
    }
    menu=movie=hint=subtitle=0;
}
}
