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
const wchar_t* headingFor(Page page,Language tr) {
    switch(page) {
        case Page::Home:return L"TINY & BIG";
        case Page::Pause:return tr(L"PAUSED",L"PAUSA");
        case Page::Campaign:return tr(L"LEVELS",L"FASES");
        case Page::Retro:return tr(L"RETRO CHALLENGES",L"DESAFIOS RETRÔ");
        case Page::Films:return tr(L"CUTSCENES",L"GRANDE TELA");
        case Page::Help:return tr(L"CONTROLS",L"CONTROLES");
        case Page::Tools:return tr(L"TOOLS",L"FERRAMENTAS");
        case Page::Settings:return tr(L"SETTINGS",L"AJUSTES");
        case Page::Comfort:return tr(L"COMFORT",L"CONFORTO");
        case Page::Language:return tr(L"LANGUAGE",L"IDIOMA");
        case Page::Confirm:return tr(L"QUIT GAME?",L"SAIR DO JOGO?");
        default:return tr(L"LOADING",L"CARREGANDO");
    }
}
StageText description(const Panel& m,const Row& row) {
    const auto tr=m.language;
    if(row.target) {
        auto& e=m.stageText(row.target);
        if(row.choice==Choice::Replay)
            return {e.title,tr(L"Restart the level",L"Recomece a fase"),
                    tr(L"from the beginning.",L"desde o início.")};
        return e;
    }
    switch(row.choice) {
        case Choice::Resume:
            return {m.stageText(m.active).title,
                    tr(L"Pick up where",L"Continue de onde"),
                    tr(L"you left off.",L"você parou.")};
        case Choice::Checkpoint:
            return {tr(L"Try again",L"Tentar de novo"),
                    tr(L"Return to your",L"Volte ao último"),
                    tr(L"last checkpoint.",L"ponto de controle.")};
        case Choice::Campaign:
            return {tr(L"Campaign",L"Campanha"),
                    tr(L"Choose one of",L"Escolha uma das"),
                    tr(L"six levels.",L"seis fases.")};
        case Choice::Retro:
            return {tr(L"Seven challenges",L"Sete desafios"),
                    tr(L"Climb the blocks",L"Supere os blocos"),
                    tr(L"and grab the pants.",L"e pegue a cueca.")};
        case Choice::Films:
            return {tr(L"Movie time",L"Sessão de cinema"),
                    tr(L"Watch the opening",L"Veja a abertura"),
                    tr(L"or the epilogue.",L"ou o epílogo.")};
        case Choice::Home:
            return {tr(L"Main menu",L"Menu inicial"),
                    tr(L"Your game stays",L"A partida fica"),
                    tr(L"paused.",L"em pausa.")};
        case Choice::Controls:
            return {tr(L"Touch controllers",L"Controles Touch"),
                    tr(L"Learn to move",L"Veja como andar"),
                    tr(L"and use your tools.",L"e usar as ferramentas.")};
        case Choice::Settings:
            return {tr(L"VR settings",L"Ajustes de VR"),
                    tr(L"Adjust comfort",L"Ajuste o conforto"),
                    tr(L"and language.",L"e o idioma.")};
        case Choice::Comfort:
            return {tr(L"Comfort",L"Conforto"),tr(L"Movement, turning,",L"Movimento, giro,"),
                    tr(L"vignette and scale.",L"vinheta e escala.")};
        case Choice::Movement:
            if(m.comfort.teleport)
                return {tr(L"A   •   Teleport",L"A   •   Teleportar"),
                        tr(L"Push left stick forward.",L"Analógico E para frente."),
                        tr(L"Aim with your left hand.",L"Mire com a mão esquerda.")};
            return {tr(L"Walk",L"Caminhada"),tr(L"Use the left stick.",L"Use o analógico esquerdo."),
                    tr(L"Select for teleport.",L"Selecione para teleportar.")};
        case Choice::Vignette:
            return {tr(L"Motion vignette",L"Vinheta em movimento"),
                    tr(L"Darken the edges",L"Escurece as bordas"),
                    tr(L"as you move.",L"durante o movimento.")};
        case Choice::Speed:
            return {tr(L"Walk speed",L"Velocidade a pé"),
                    tr(L"Stick limit   ",L"Limite do analógico   ")+std::to_wstring(m.comfort.speed)+L"%",
                    tr(L"Full for long jumps.",L"Normal para saltos longos.")};
        case Choice::Direction:
            return {tr(L"Walk direction",L"Direção a pé"),
                    tr(L"Follow your gaze",L"Siga o olhar ou a mira"),
                    tr(L"or the left controller.",L"do controle esquerdo.")};
        case Choice::Languages:case Choice::English:case Choice::Portuguese:
            return {tr(L"VR interface",L"Interface de VR"),
                    tr(L"Menus and tips only.",L"Menus e dicas do mod."),
                    tr(L"Dialogue stays in English.",L"As falas ficam em inglês.")};
        case Choice::Story:
            return {tr(L"Level intros",L"Cenas de entrada"),
                    tr(L"Watch cutscenes",L"As cenas aparecem"),
                    tr(L"on a fixed screen.",L"em uma tela fixa.")};
        case Choice::Turn:
            return {tr(L"Snap turn",L"Giro em passos"),
                    tr(L"Use the right stick",L"Use o analógico"),
                    tr(L"to turn.",L"direito para girar.")};
        case Choice::Scale:
            return {tr(L"World scale",L"Tamanho do mundo"),
                    tr(L"Lower values make",L"Um valor menor deixa"),
                    tr(L"the world feel larger.",L"o cenário maior.")};
        case Choice::Height:
            return {tr(L"Eye height",L"Altura dos olhos"),
                    tr(L"Higher values",L"Um valor maior"),
                    tr(L"raise the camera.",L"eleva a câmera.")};
        case Choice::Defaults:
            return {tr(L"Defaults",L"Padrões"),
                    tr(L"Reset comfort and",L"Restaura conforto"),
                    tr(L"level intros only.",L"e aberturas de fase.")};
        case Choice::Radio:case Choice::NextSong:
            return {tr(L"Radio",L"Rádio"),
                    tr(L"Play the tapes",L"Toque as fitas que"),
                    tr(L"you have found.",L"você já encontrou.")};
        case Choice::Skip:
            return {tr(L"Skip cutscene",L"Pular cena"),
                    tr(L"Jump to the end",L"Avance até o final"),
                    tr(L"of this scene.",L"desta exibição.")};
        case Choice::Close:case Choice::Confirm:
            return {tr(L"End session",L"Encerrar sessão"),
                    tr(L"Unsaved progress",L"O trecho sem salvar"),
                    tr(L"will be lost.",L"será perdido.")};
        default:
            return {tr(L"Back",L"Voltar"),
                    tr(L"Return to the",L"Retorne à tela"),
                    tr(L"previous screen.",L"anterior.")};
    }
}

void guide(Paper& g,bool tools,Language tr,const Comfort& c) {
    auto walk=c.handRelative?tr(L"Follow left-hand aim",L"Andar conforme a mão E"):
                             tr(L"Move where you look",L"Andar conforme o olhar");
    struct Tip {const wchar_t* label;const wchar_t* detail;};
    const Tip move[]={{tr(L"Left stick",L"Analógico esquerdo"),c.teleport?tr(L"Forward + A to teleport",L"Frente + A para teleportar"):walk},
                      {tr(L"Right stick",L"Analógico direito"),tr(L"Snap turn",L"Girar por etapas")},
                      {L"A  /  X",tr(L"Jump  /  Recenter",L"Pular  /  Recentralizar")},
                      {tr(L"Both sticks",L"Dois analógicos"),tr(L"Hold 0.7 s for checkpoint",L"Pressione 0,7 s para voltar")},
                      {L"Y",tr(L"Tap to pause",L"Toque para pausar")},
                      {tr(L"Hold Y for 1.6 s",L"Y por 1,6 s"),tr(L"End session",L"Encerrar a sessão")}};
    const Tip act[]={{tr(L"Laser  •  Right trigger",L"Laser  •  Gatilho D"),tr(L"Aim and hold the trigger.",L"Mire e segure o gatilho.")},
                     {tr(L"Cutting line",L"Linha de corte"),tr(L"Move your hand and release.",L"Mova a mão e solte.")},
                     {tr(L"Hook  •  Left trigger",L"Gancho  •  Gatilho E"),tr(L"Hold until it sticks.",L"Segure até prender.")},
                     {tr(L"Pull",L"Puxar"),tr(L"Pull back or walk away.",L"Recue a mão ou ande.")},
                     {tr(L"Rocket  •  B",L"Foguete  •  B"),tr(L"Tap to attach.",L"Toque para fixar.")},
                     {tr(L"Thrust",L"Empuxo"),tr(L"Hold B once attached.",L"Segure B após a chegada.")}};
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
// Center both apertures on the same head-forward ray. The engine renders
// a square; its per-eye OpenXR crop is asymmetric and happens afterwards.
void vignette(const Tracking& t,Pose view,int level,float strength) {
    if(!level || strength<=0)return;
    struct Profile {float inner,outer,opacity;};
    constexpr Profile presets[]={{38,54,.68f},{31,49,.85f},{24,43,.97f}};
    const auto p=presets[std::clamp(level,1,3)-1];
    constexpr int steps=64,bands=7;
    static const auto circle=[](){
        std::array<Vec,steps> v{};
        for(int j=0;j<steps;j++)v[j]={std::cos(j*2*pi/steps),std::sin(j*2*pi/steps),0};
        return v;
    }();
    const auto inv=view.q.inverse();
    Vec axis=inv.rotate(t.forward());
    Vec up=inv.rotate(t.eyes[0].pose.q.up()+t.eyes[1].pose.q.up());
    Vec right=axis.cross(up).unit();
    up=right.cross(axis).unit();
    glShadeModel(GL_SMOOTH);
    auto radius=[&](int i){return i>bands?36.f:std::tan(rad(p.inner+(p.outer-p.inner)*i/bands));};
    auto opacity=[&](int i){
        float f=std::min(1.f,float(i)/bands);
        return p.opacity*strength*f*f*(3.f-2.f*f);
    };
    for(int i=0;i<=bands;++i){
        float a=radius(i),b=radius(i+1),lo=opacity(i),hi=opacity(i+1);
        glBegin(GL_QUAD_STRIP);
        for(int j=0;j<=steps;++j) {
            auto d=circle[j%steps];
            Vec ray=right*d.x+up*d.y;
            glColor4f(0,0,0,lo);vertex(axis+ray*a);
            glColor4f(0,0,0,hi);vertex(axis+ray*b);
        }
        glEnd();
    }
    glShadeModel(GL_FLAT);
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
    const auto tr=m.language;
    Paper g(1200,800);
    g.block(0,0,1200,800,shadow);g.block(10,10,1190,790,wheat);
    g.poly({{19,23},{1166,18},{1180,672},{32,752}},white);
    for(int j=0;j<12;j++)
        g.poly({{740+18*j,43},{750+18*j,43},{723+18*j,110},{713+18*j,110}},wheat);
    g.block(49,128,1151,135,ink);
    g.print(headingFor(loading?Page::Game:m.page,tr),55,82,80,ink,650,false,true);
    g.poly({{962,42},{1162,42},{1136,113},{937,113}},ink);
    g.poly({{954,38},{1154,38},{1128,107},{929,107}},clay);
    g.print(L"VR",1041,71,55,white,152,true,true);
    for(int j=0;j<3;j++){g.dot(29,27+366*j,6,ink);g.dot(1171,27+366*j,6,ink);}
    if(loading){
        postcard(g,m.valid(m.target)?m.entry(m.target).group:1);
        g.print(m.valid(m.target)?m.stageText(m.target).title:tr(L"Main menu",L"Menu inicial"),61,299,53,ink,555,false,true);
        g.print(tr(L"Preparing the scene…",L"Preparando o cenário…"),61,370,36,marine,563);
        for(int j=0;j<20;j++)g.poly({{60+54*j,527},{100+54*j,527},{85+54*j,574},{45+54*j,574}},j<6?clay:ink);
        g.send(menu);return;
    }
    for(int i=0;i<int(m.rows.size());i++){
        auto& row=m.rows[i];
        const int y=m.rowY(i);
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
        if(row.choice==Choice::English || row.choice==Choice::Portuguese) {
            const bool current=(row.choice==Choice::Portuguese)==tr.ptBR;
            g.dot(97,y-2,19,hot?marine:sky);
            g.dot(97,y-2,15,hot?gold:ink);
            if(current)g.poly({{85,y-3},{89,y-7},{95,y-1},{105,y-12},{110,y-8},
                              {95,y+8}},hot?ink:sky);
            x=137;
        } else if(index && row.target) {
            g.print(L"0"+std::to_wstring(i+1),96,y-1,28,hot?marine:sky,54,true,true);
            g.block(133,y-19,136,y+19,hot?marine:0x45717b);x=157;
        }
        g.print(row.label,x,y-2,38,color,583-x,false,hot);
    }
    if(m.page==Page::Help || m.page==Page::Tools){
        guide(g,m.page==Page::Tools,tr,m.comfort);
        bool tools=m.page==Page::Tools;
        g.print(tools?tr(L"ONE AT A TIME",L"UMA DE CADA VEZ"):
                      tr(L"NAVIGATION",L"PARA NAVEGAR"),
                66,430,38,ink,541,false,true);
        g.print(tools?tr(L"Release one tool",L"Solte uma ferramenta"):
                      tr(L"Point and pull the trigger",L"Aponte e use o gatilho"),
                66,495,35,ink,542);
        g.print(tools?tr(L"before using another.",L"antes de usar a outra."):
                      tr(L"or use the stick and A.",L"ou use o analógico e A."),
                66,543,35,ink,542);
        g.print(tools?tr(L"Find tools as you play.",L"Novos itens ao jogar."):
                      tr(L"Press B to go back.",L"B volta uma tela."),
                66,629,35,marine,542);
    } else {
        auto& row=m.rows.at(m.selected);
        int group=m.valid(row.target)?m.entry(row.target).group:
                  row.choice==Choice::Retro?2:row.choice==Choice::Films?3:m.entry(m.active).group;
        postcard(g,group);
        auto info=description(m,row);
        g.block(671,420,1153,724,ink);
        g.block(699,450,800,462,group==2?sky:gold);
        g.print(info.title,697,518,41,group==2?sky:gold,421,false,true);
        g.print(info.line1,697,602,35,white,427);
        g.print(info.line2,697,650,35,white,427);
    }
    g.block(46,739,1153,782,ink);
    g.print(tr(L"Trigger or A   •   Select",L"Gatilho ou A   •   Escolher"),66,759,28,white,402);
    g.print(m.page==Page::Home?tr(L"X   •   Recenter",L"X   •   Centralizar"):tr(L"B   •   Back",L"B   •   Voltar"),585,759,28,sky,274,true);
    g.print(m.hasGame?tr(L"Y   •   Resume",L"Y   •   Retomar"):tr(L"Hold Y  1.6 s   •   Quit",L"Y  1,6 s   •   Sair"),971,759,28,white,316,true);
    g.send(menu);
}
void Board::paintHint(const StageText& e,int mask,Language tr,int kind) {
    std::wstring line=e.line1+L" "+e.line2;
    if(kind==2)line=tr(L"Left trigger   •   Attach the hook and pull.",L"Gatilho esquerdo   •   Prenda o gancho e puxe.");
    if(kind==1)line=tr(L"Right trigger   •   Aim, move your hand and release.",L"Gatilho direito   •   Mire, mova a mão e solte.");
    if(kind==4)line=tr(L"B   •   Tap to attach. Hold for thrust.",L"B   •   Toque para fixar. Segure para dar empuxo.");
    if(kind==8)line=tr(L"Y   •   Menu and controls",L"Y   •   Menu e controles");
    if(kind==16)line=tr(L"A   •   Teleport     Release stick to cancel",L"A   •   Teleportar     Solte o analógico para cancelar");
    if(kind==17)line=tr(L"Blocked   •   Aim at clear ground",L"Bloqueado   •   Mire em chão livre");
    Paper g(1000,88);
    g.block(0,0,1000,88,shadow);g.block(7,7,20,81,kind==17?clay:kind==16 || mask?sky:gold);
    g.print(line,511,44,40,white,933,true);
    g.send(hint);
}
void Board::paintCaption(Language tr){
    const auto lines=Caption::wrap(Caption::controls(speech.words,tr),51);
    const int width=1216,height=68+50*int(lines.size());
    Paper g(width,height);
    const Hue accent=speech.speaker==L"radio"?sky:speech.speaker==L"big"?0xff815a:gold;
    const wchar_t* name=speech.speaker==L"radio"?tr(L"RADIO",L"RÁDIO"):speech.speaker==L"big"?L"BIG":
                        speech.speaker==L"robot"?tr(L"ROBOT",L"ROBÔ"):L"TINY";
    g.block(0,0,width,height,shadow);
    g.block(0,0,12,height,accent);
    g.print(name,41,29,32,accent,215,false,true);
    if(speech.prompt()){
        g.dot(969,30,21,gold);g.print(L"A",969,29,28,ink,31,true,true);
        g.print(tr(L"Continue",L"Continuar"),1009,29,32,white,180);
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
void Board::draw(const Panel& m,const Tracking& t,int eye,bool cinema,int available,uint64_t now,const Teleport& teleport) {
    if(priorLanguage!=m.language) {
        priorLanguage=m.language;
        priorMask=-1;priorPage=Page::Game;
        speech.dirty=true;speech.anchored=false;
    }
    const bool playing=!cinema && !m.open() && !m.target;
    const bool aiming=playing && teleport.aiming && teleport.visible;
    if(!aiming)teleportAnchored=false;
    if(playing && !aiming && !speech.active && now>=hiddenAt && now>=blinkUntil && motion.fade==0)return;
    constexpr Hue full=0xffffff;
    auto view=t.eyes[eye].pose;
    RenderState state(Projection::from(t.eyes[eye].fov).tangent,50);
    glDisable(GL_DEPTH_TEST);glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    if(playing) {
        if(now<blinkUntil) {
            shade(.82f*std::min(1.f,(blinkUntil-now)/115.f),0);
            return;
        }
        vignette(t,view,m.comfort.vignette,motion.strength());
    }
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
    } else if(speech.active && !aiming) {
        if(speech.dirty || !subtitle)paintCaption(m.language);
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
    } else if(!cinema && (aiming || now<hiddenAt)){
        const int kind=aiming?(teleport.valid?16:17):message;
        if(aiming && !teleportAnchored) {
            // Keep the lower half of the view clear for short landing arcs.
            teleportPose=horizon(t,2.f,-.78f);
            teleportAnchored=true;
        }
        if(priorMask!=available || priorMessage!=kind || !hint){
            paintHint(m.stageText(m.active),available,m.language,kind);
            priorMask=available;priorMessage=kind;
        }
        float a=aiming?1.f:std::min(1.f,float(hiddenAt-now)/450);
        quad(view,aiming?teleportPose:caption,2.0f,.176f,0,hint,full,a);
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
