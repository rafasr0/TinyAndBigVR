#include "common.hpp"
#include "visual.hpp"

// Original models in millimetres. +X is right, +Y up, +Z down the barrel.
// Keep the entire draw inside the scene's own depth pass and restore the
// engine's OpenGL state, including the legacy programs used by Cg.
namespace vr {
namespace {
using Color=unsigned;
constexpr Color ink=0x201c26, seal=0x392f34, rubber=0x443945,
    steel=0x7d8989, lightMetal=0xbbc7ba, ivory=0xffe8b3, ochre=0xd48a3a,
    gold=0xffbf47, blue=0x138498, jade=0x23c5c7, cyan=0x38fbff, snow=0xedffff,
    rust=0x994327, orange=0xee672c, red=0xe53528, wine=0x8a2e32, leather=0x815138;

struct State {
    PFNGLUSEPROGRAMPROC use=glproc<PFNGLUSEPROGRAMPROC>("glUseProgram");
    PFNGLACTIVETEXTUREPROC texture=glproc<PFNGLACTIVETEXTUREPROC>("glActiveTexture");
    GLint program{},active{},mode{};
    State(float tangent,float farPlane) {
        glGetIntegerv(GL_CURRENT_PROGRAM,&program);
        glGetIntegerv(GL_ACTIVE_TEXTURE,&active);
        glGetIntegerv(GL_MATRIX_MODE,&mode);
        glPushAttrib(GL_ALL_ATTRIB_BITS);
        use(0);
        glDisable(GL_VERTEX_PROGRAM_ARB);glDisable(GL_FRAGMENT_PROGRAM_ARB);
        glDisable(GL_CULL_FACE);glDisable(GL_LIGHTING);glDisable(GL_FOG);
        glDisable(GL_BLEND);glDisable(GL_ALPHA_TEST);glDisable(GL_STENCIL_TEST);
        glDisable(GL_SCISSOR_TEST);glDisable(GL_POLYGON_OFFSET_FILL);
        glDisable(GL_COLOR_LOGIC_OP);glDisable(GL_FRAMEBUFFER_SRGB);
        GLint n=0;glGetIntegerv(GL_MAX_TEXTURE_UNITS,&n);
        for(int i=0;i<n;i++){
            texture(GL_TEXTURE0+i);
            glDisable(GL_TEXTURE_1D);glDisable(GL_TEXTURE_2D);glDisable(GL_TEXTURE_3D);
            glDisable(GL_TEXTURE_CUBE_MAP);glDisable(GL_TEXTURE_RECTANGLE);
        }
        texture(GL_TEXTURE0);
        glEnable(GL_DEPTH_TEST);glDepthMask(GL_TRUE);glDepthFunc(GL_LEQUAL);
        glDepthRange(0,1);glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
        glPolygonMode(GL_FRONT_AND_BACK,GL_FILL);glShadeModel(GL_FLAT);
        glMatrixMode(GL_PROJECTION);glPushMatrix();glLoadIdentity();
        double bound=nearPlane*tangent;
        glFrustum(-bound,bound,-bound,bound,nearPlane,farPlane);
        glMatrixMode(GL_MODELVIEW);glPushMatrix();glLoadIdentity();
    }
    ~State() {
        glMatrixMode(GL_MODELVIEW);glPopMatrix();
        glMatrixMode(GL_PROJECTION);glPopMatrix();
        glMatrixMode(mode);glPopAttrib();use(program);texture(active);
    }
};

inline void color(Color c,float light=1.f,float alpha=1.f) {
    float f=light/255.f;
    glColor4f(float(c>>16)*f,float((c>>8)&255)*f,float(c&255)*f,alpha);
}
inline void vertex(Vec v){glVertex3f(v.x,v.y,v.z);}

struct Painter {
    Vec light,eye;
    Painter(Pose origin,Pose view,float scale) {
        const Quat inv=view.q.inverse();
        // Rotation from instrument space to eye space.
        Vec r=origin.q.right(),u=origin.q.up(),f=origin.q.forward();
        Vec d=view.p-origin.p;
        eye=Vec{d.dot(r),d.dot(u),d.dot(f)}*(1000.f/scale);
        Vec sun=Vec{.48f,.80f,-.38f}.unit();
        light={sun.dot(r),sun.dot(u),sun.dot(f)};
        r=inv.rotate(r)*(scale*.001f);
        u=inv.rotate(u)*(scale*.001f);
        f=inv.rotate(f)*(scale*.001f);
        Vec p=inv.rotate(origin.p-view.p);
        GLfloat mat[]={r.x,r.y,r.z,0,u.x,u.y,u.z,0,f.x,f.y,f.z,0,p.x,p.y,p.z,1};
        glLoadMatrixf(mat);
        glBegin(GL_TRIANGLES);
    }
    ~Painter(){glEnd();glLoadIdentity();}
    void face(Vec a,Vec b,Vec c,Vec d,Vec normal,Color tint,bool outline,bool emit=false){
        float cosine=normal.dot(eye-a);
        if((cosine>0)==outline)return;
        float sun=normal.dot(light);
        float value=sun>.60f?1.10f:sun>.13f?.96f:sun>-.32f?.79f:.59f;
        if(cosine<(eye-a).length()*.13f)value*=.70f;
        color(outline?ink:tint,outline || emit ? 1.f:value);
        vertex(a);vertex(b);vertex(c);
        vertex(a);vertex(c);vertex(d);
    }
    // Draw an enlarged, inside-out shell for the ink outline, then the
    // front faces. The depth buffer handles intersections and the fingers.
    void tube(Vec a,Vec b,float ra,float rb,Color tint,int n=10,float edge=1.35f,bool emit=false) {
        Vec axis=(b-a).unit();
        Vec u=axis.cross(std::abs(axis.y)>.94f?Z:Y).unit(),v=axis.cross(u);
        float length=(b-a).length();
        if(length<.01f)return;
        float slope=(ra-rb)/length;
        float step=2*pi/n;
        Vec prev=u*std::cos(-.5f*step)+v*std::sin(-.5f*step);
        for(int i=0;i<n;i++) {
            float theta=step*(i+.5f);
            Vec next=u*std::cos(theta)+v*std::sin(theta);
            Vec normal=((prev+next).unit()+axis*slope).unit();
            for(int k=edge>0?1:0;k>=0;k--) {
                float w=k*edge;
                Vec p=a-axis*w,q=b+axis*w;
                Vec p0=p+prev*(ra+w),p1=p+next*(ra+w);
                Vec q0=q+prev*(rb+w),q1=q+next*(rb+w);
                face(p0,p1,q1,q0,normal,tint,k,emit);
                face(p,p0,p1,p,axis*(-1),tint,k,emit);
                face(q,q1,q0,q,axis,tint,k,emit);
            }
            prev=next;
        }
    }
    void barrel(float a,float b,float ra,float rb,Color c,int n=12,float edge=1.35f,bool lit=false) {
        tube({0,0,a},{0,0,b},ra,rb,c,n,edge,lit);
    }
    void rod(Vec a,Vec b,float r,Color tint,float edge=1.f) {tube(a,b,r,r,tint,8,edge);}
    void box(Vec p,Vec half,Color c,float edge=1.2f,bool lit=false){
        for(int k=edge>0?1:0;k>=0;k--){
            Vec dim=half+Vec{1,1,1}*(edge*k);
            Vec x=X*dim.x,y=Y*dim.y,z=Z*dim.z;
            for(float s:{-1.f,1.f}){
                Vec t=p+x*s;
                face(t-y-z,t+y-z,t+y+z,t-y+z,X*s,c,k,lit);
                t=p+y*s;
                face(t-x-z,t+x-z,t+x+z,t-x+z,Y*s,c,k,lit);
                t=p+z*s;
                face(t-x-y,t+x-y,t+x+y,t-x+y,Z*s,c,k,lit);
            }
        }
    }
    void glove(float sign,bool down,Color accent) {
        // Palm, leather wrist seal, layered canvas cuff.
        Vec wrist={sign*5,-66,-36},arm={sign*11,-92,-76};
        Vec along=(wrist-arm).unit();
        tube(arm,wrist,42,40,seal,12,1.8f);
        tube(arm+along*5,wrist,43,42,leather,12,1);
        tube(arm+along*8,arm+along*15,45,45,accent,12,.85f);
        tube(arm+along*19,arm+along*23,44,44,ochre,12,.6f);
        tube(arm+along*26,arm+along*41,45,44,rubber,12,1);
        // Padded return at the wrist and small rivets on the strap.
        tube(arm-along*7,arm,37,43,leather,12,.9f);
        tube(arm-along*10,arm-along*7,28,34,seal,12,.6f);
        tube(arm-along*13,arm-along*10,17,27,rubber,12,.4f);
        for(float side:{-1.f,1.f}){
            Vec a=arm+along*34+X*(side*40);
            tube(a,a+X*(10*side),9,9,ochre,8,.9f);
            tube(a+X*(10*side),a+X*(12*side),4,4,ivory,6,.5f);
        }
        Vec clasp=arm+along*33+Vec{0,34,-24};
        box(clasp,{12,5,6},ochre);
        box(clasp+Vec{0,4,-4},{6,2,2},ivory,.5f);
        tube(wrist,Vec{0,-55,-6},39,42,rubber,10,1.75f);
        tube({0,-98,-16},{0,-12,5},33,39,leather,9,1.4f);
        box({0,-45,7},{16,56,17},seal);
        // Four curled fingers and the opposite thumb. The index moves
        // towards the trigger independently.
        for(int i=0;i<4;i++) {
            float y=-23.f-18.5f*i;
            float z=i==0 && !down?39.f:27.f-i*3.f;
            float r=i==0?10.f:10.5f-i*.45f;
            Vec a{30*sign,y,-3.f-i*5.f},b{26*sign,y,z-5},d{-13*sign,y,z};
            rod(a,b,r,rubber,1.05f);
            rod(b,d,r,i==0?leather:0xa86d43,1.12f);
            rod(d,d+Vec{-6*sign,1,-10},r,rubber,.8f);
        }
        rod({-20*sign,-61,-19},{-33*sign,-37,-9},15,leather,1.2f);
        rod({-33*sign,-37,-9},{-23*sign,-29,20},12,0xb6784a,1.2f);
        rod({-23*sign,-29,18},{-14*sign,-29,25},11,rubber,.9f);
        box({0,-98,-14},{22,6,21},rubber);
        box({0,-99,-36},{14,3,2},accent,.55f);
    }
    void gauge(float z,float radius,Color accent,int ticks,float power) {
        barrel(z-5,z,radius,radius,seal,12,.9f);
        barrel(z-8,z-5,radius-3,radius-3,lightMetal,12,.5f);
        barrel(z-9,z-8,radius-6,radius-6,ink,12,.25f);
        for(int i=0;i<ticks;i++) {
            float a=pi*(.13f+.74f*i/std::max(1,ticks-1));
            Vec n{std::cos(a),std::sin(a),0};
            box(Vec{0,0,z-10}+n*(radius-11),{1.2f,1.9f,.7f},accent,0,true);
        }
        Vec pivot{0,-2,z-11};
        float angle=2.27f-1.52f*power;
        tube(pivot,pivot+Vec{std::cos(angle),std::sin(angle),0}*(radius-10),2,.8f,ivory,6,0,true);
        tube(pivot,pivot-Z*1.5f,2.6f,2.6f,accent,8,0,true);
    }

    void laser(bool active,float strength) {
        barrel(-42,37,35,40,blue,10,2);
        barrel(-43,-33,37,37,ochre);
        barrel(-33,-28,38,38,ivory);
        barrel(32,52,42,38,seal);
        barrel(34,45,43,43,lightMetal);
        barrel(51,154,29,29,ink);
        barrel(55,145,26,26,active?snow:cyan,12,0,true);
        for(int i=0;i<5;i++){
            float s=60+i*18.f;
            barrel(s,s+9,33,33,blue,10,.8f);
            barrel(s,s+3,33.5f,33.5f,jade,10,.2f);
        }
        for(float sign:{-1.f,1.f}) {
            box({sign*30,1,97},{5,9,50},steel);
            rod({30*sign,11,47},{29*sign,11,147},3.2f,ivory);
            box({26*sign,20,4},{8,10,22},blue);
            for(int i=0;i<3;i++)box({sign*26,31,-8+10.f*i},{6,1.4f,2.1f},ink,.12f);
        }
        box({0,34,1},{8,7,28},seal);
        box({0,42,1},{5,1.4f,22},cyan,.1f,true);
        barrel(143,154,39,39,ochre,10);
        barrel(154,167,37,33,blue,10);
        barrel(167,195,31,21,ink,10);
        barrel(173,180,30,29,active?snow:cyan,10,.4f,true);
        barrel(196,206,20,20,ivory);
        barrel(207,219,18,13,cyan,10,.4f,true);
        gauge(-43,29,active?snow:cyan,7,strength);
    }
    void hook(bool active,float pull) {
        barrel(-34,52,32,34,rust);
        barrel(-32,-21,34,35,orange);
        barrel(-18,6,34,34,ivory);
        barrel(8,26,34,33,orange);
        gauge(-35,26,gold,5,pull);
        // Transverse drum, wound cord, and a pawl.
        Vec hub{0,12,74};
        rod(hub-X*58,hub+X*58,43,seal,1.6f);
        for(int i=0;i<10;i++) {
            float x=-41.f+i*8.3f;
            tube(hub+X*x,hub+X*(x+7),44,45,i%3?ochre:gold,14,.6f);
        }
        for(float s:{-1.f,1.f}){
            Vec right=X*s;
            tube(hub+right*43,hub+right*50,52,51,orange,12,1.45f);
            tube(hub+right*50,hub+right*55,41,39,seal);
            tube(hub+right*55,hub+right*61,28,26,ochre);
            tube(hub+right*61,hub+right*66,12,12,steel,6);
            Vec p=hub+right*66;
            float wind=2.5f+pull*2*pi;
            Vec handle=p+Vec{0,30*std::sin(wind),30*std::cos(wind)};
            rod(p,handle,5,ivory);
            tube(handle,handle+right*13,8,8,rubber);
            rod({s*30,-10,9},{s*44,-1,60},8,steel);
        }
        barrel(112,172,26,20,steel);
        barrel(128,141,27,27,rust);
        barrel(150,162,27,26,gold);
        barrel(166,179,21,18,ink);
        barrel(179,185,15,14,orange);
        if(active)return;
        barrel(184,245,10,6,lightMetal,8);
        for(int i=0;i<3;i++) {
            float theta=(2*pi*i)/3.f+pi/2.f;
            Vec arm={std::cos(theta),std::sin(theta),0};
            Vec a=Z*230+arm*5,b=Z*224+arm*38,c=Z*196+arm*57,d=Z*176+arm*48;
            tube(a,b,10,9,steel,7);
            tube(b,c,10,8,lightMetal,7);
            tube(c,d,9,.2f,ivory,6);
            tube(a,a+arm*12,12,12,orange,7);
        }
    }
    void rocket(bool active) {
        barrel(-36,41,29,38,wine);
        barrel(-48,-25,41,26,steel);
        barrel(-51,-48,38,38,ink);
        barrel(-53,-51,27,28,active?gold:rust,12,.4f,true);
        barrel(-54,-53,16,16,active?snow:orange,12,.4f,true);
        barrel(20,137,41,41,ivory,12,2);
        barrel(16,30,43,43,red);
        barrel(40,50,42,42,wine);
        barrel(92,116,42,42,red);
        barrel(122,129,42,42,ochre);
        barrel(137,178,43,33,red);
        barrel(178,220,33,12,red);
        barrel(220,235,12,3,ivory);
        for(int i=0;i<3;i++){
            float theta=(2*pi*i)/3.f+pi/2.f;
            Vec v{std::cos(theta),std::sin(theta),0};
            for(int j=0;j<6;j++) {
                Vec a=v*(35.f+j*7)-Z*(j*4.f);
                tube(a,a+Z*(75.f-j*9),6,5,red,6,.8f);
            }
            tube(v*64-Z*16,v*64,7,6,ivory,7);
        }
        for(float s:{-1.f,1.f}) {
            Vec c={s*39,0,68};
            tube(c,c+X*(s*4),16,16,steel);
            tube(c+X*(s*4),c+X*(s*6),10,10,blue);
        }
    }
};

struct Pointer {
    Pose view;
    Vec eye(Vec p) const {return view.q.inverse().rotate(p-view.p);}
    // A ribbon in eye space with a floor on its angular width for distant
    // targets. Both endpoints and all ring vertices stay in world space.
    void line(Vec a,Vec b,float thickness,Color c,float alpha,float radius=0) const {
        a=eye(a);b=eye(b);
        if(a.z>=0 && b.z>=0)return;
        Vec axis=a.cross(b).unit();
        Vec wa=axis*std::max(radius,thickness*std::abs(a.z));
        Vec wb=axis*std::max(radius,thickness*std::abs(b.z));
        color(c,1,alpha);
        vertex(a-wa);vertex(a+wa);vertex(b+wb);vertex(b-wb);
    }
    void ring(Vec p,Vec u,Vec v,float size,Color tint,float width,float alpha) const {
        Vec last=p+u*size;
        for(int i=1;i<=24;i++) {
            float theta=i*2*pi/24;
            Vec end=p+(u*std::cos(theta)+v*std::sin(theta))*size;
            line(last,end,width,tint,alpha);
            last=end;
        }
    }
    void draw(const Rig& r,int hand) const {
        const bool right=hand==1;
        auto& pad=r.pad;
        bool rocket=right && (pad.rocketMode || pad.tool==Tool::Rocket);
        bool active=right?(pad.tool==Tool::Laser || pad.tool==Tool::Rocket):pad.tool==Tool::Rope;
        if(!active && pad.tool!=Tool::None)return;
        auto& aim=r.aim[hand];
        auto& touch=r.hits[hand];
        float scale=r.origin.scale;
        Vec muzzle=aim.p+aim.q.forward()*((right?.218f:(active?.184f:.243f))*scale);
        Vec target=touch.valid?touch.point:aim.p+aim.q.forward()*(20.f*scale);
        Vec ray=target-muzzle;
        float d=ray.length();
        if(d<.025f)return;
        Color tint=right?(rocket?orange:cyan):gold;
        if(!right && touch.attached) {
            Vec old=muzzle;
            for(int i=1;i<=24;i++){
                float t=i/24.f;
                Vec p=muzzle+ray*t-Y*(.019f*d*t*(1.f-t));
                line(old,p,.0035f,ink,1,.006f*scale);
                line(old,p,.0019f,i%2?ochre:gold,1,.0038f*scale);
                old=p;
            }
            return;
        }
        Vec firstPoint=muzzle+ray.unit()*std::min(.32f*scale,d);
        if(active) {
            line(muzzle,target,.006f,tint,.32f,.0017f*scale);
            line(muzzle,target,.0027f,tint,1.f,.0011f*scale);
            line(muzzle,target,.0012f,snow,1.f,.0006f*scale);
        } else {
            line(muzzle,firstPoint,.0018f,tint,.9f,.0013f*scale);
            line(firstPoint,target,.0014f,tint,right?.58f:.33f);
        }
        if(!touch.valid)return;
        Vec normal=touch.normal;
        if(normal.dot(ray)>0)normal=normal*(-1);
        Vec pos=target-ray.unit()*std::max(.002f,d*.0016f);
        Vec h=normal.cross(Y);
        if(h.length()<.1f)h=normal.cross(X);
        h=h.unit();
        Vec v=h.cross(normal).unit();
        float size=std::max(.006f,d*(active?.018f:.012f));
        ring(pos,h,v,size,ink,.0039f,.90f);
        ring(pos,h,v,size,tint,.0022f,1);
        for(Vec dir:{h,h*(-1),v,v*(-1)}) {
            line(pos+dir*size*.87f,pos+dir*size*1.65f,.0017f,tint,.92f);
        }
        if(right && pad.tool==Tool::Laser) {
            const Vec from=r.pad.ray.p;
            for(int k=1;k<=Rig::spans*2;k++) {
                if(!r.pointValid[k] || !r.pointValid[k-1])continue;
                Vec a=from+(r.line[k-1]-from)*.993f;
                Vec b=from+(r.line[k]-from)*.993f;
                line(a,b,.0062f,blue,.62f);
                line(a,b,.0029f,cyan,1);
                line(a,b,.0011f,snow,1);
            }
        }
    }
};
}
void drawTools(const Rig& r,int eye,float farPlane) {
    if(!r.tracked[0] && !r.tracked[1])return;
    State state(r.projection[eye].tangent,farPlane);
    auto& view=r.eyes[eye];
    for(int i=0;i<2;i++)if(r.tracked[i]) {
        Painter pen(r.aim[i],view,r.origin.scale);
        bool rocket=!r.cutting && (r.pad.rocketMode || r.pad.tool==Tool::Rocket);
        bool active=i?r.pad.tool==Tool::Laser || r.pad.tool==Tool::Rocket:r.pad.tool==Tool::Rope;
        pen.glove(i?1.f:-1.f,active,i?(rocket?red:jade):orange);
        if(!i)pen.hook(active,r.pad.pull);
        else if(rocket)pen.rocket(active);
        else pen.laser(active || r.cutting,r.cutting?1.f:std::hypot(r.pad.cutX,r.pad.cutY));
    }
    if(r.cutting)return;
    glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glBegin(GL_QUADS);
    Pointer pointer{view};
    for(int i=0;i<2;i++)if(r.tracked[i])pointer.draw(r,i);
    glEnd();
}
}
